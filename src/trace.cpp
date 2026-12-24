#include "adi/trace.hpp"
#include "adi/sha256.hpp"
#include <stdexcept>

namespace adi::ptah {
namespace {
std::uint16_t bucket(std::string_view bytes, std::size_t i) {
    const auto* p = reinterpret_cast<const unsigned char*>(bytes.data()+i);
    const std::uint32_t key = (std::uint32_t(p[0])<<16) | (std::uint32_t(p[1])<<8) | p[2];
    return static_cast<std::uint16_t>((key*2654435761u)>>16);
}

std::string fingerprint(const Document& doc) {
    Sha256 hash;
    hash.update(std::to_string(doc.mode.size())+"#");
    hash.update(doc.mode);
    hash.update(doc.bytes);
    return hash.hex_digest();
}

void observe(std::vector<Observation>& observations, const Key& key, const std::string& value) {
    Observation o;
    o.subject_id=key.subject;
    o.permission_scope=key.scope;
    o.provenance.source=key.source;
    o.provenance.revision="1";
    o.provenance.content_sha256=value;
    o.uncertainty.abstained=false;
    o.fields["digest"]=TypedValue{value};
    observations.push_back(std::move(o));
}
} // namespace

LiteralIndex::LiteralIndex(Documents docs):postings_(65536) {
    if(docs.size()>16384) throw std::length_error("document capacity");
    std::size_t total=0;
    for(auto& [path,doc]:docs){
        if(doc.bytes.size()>16*1024*1024-total)
            throw std::length_error("index capacity");
        total+=doc.bytes.size();
        if(doc.bytes.find('\0')!=std::string::npos) continue;
        files_.emplace_back(path,std::move(doc));
        const auto& text=files_.back().second.bytes;
        std::size_t row=1;
        for(std::size_t start=0;start<text.size();++row){
            auto end=text.find('\n',start);
            if(end==std::string::npos) end=text.size();
            if(lines_.size()>=500000) throw std::length_error("line capacity");
            auto id=static_cast<std::uint32_t>(lines_.size());
            auto last=end;
            if(last<text.size() && last>start && text[last-1]=='\r') --last;
            lines_.push_back({files_.size()-1,row,start,last-start});
            for(auto i=start;i+2<last;++i){
                auto& list=postings_[bucket(text,i)];
                if(list.empty() || list.back()!=id) list.push_back(id);
            }
            start=end+1;
        }
    }
}

std::vector<Match> LiteralIndex::find(std::string_view q) const {
    if(q.empty() || q.size()>4096 || q.find_first_of("\n\0",0,2)!=std::string_view::npos)
        throw std::invalid_argument("expected single line literal");
    const std::vector<std::uint32_t>* rare=nullptr;
    for(std::size_t i=0;i+2<q.size();++i){
        const auto& list=postings_[bucket(q,i)];
        if(!rare || list.size()<rare->size()) rare=&list;
        if(rare->empty()) return {};
    }
    std::vector<Match> out;
    auto check=[&](std::size_t id){
        const auto& line=lines_[id];
        const auto& [path,doc]=files_[line.file];
        auto bytes=std::string_view(doc.bytes).substr(line.start,line.length);
        auto pos=bytes.find(q);
        if(pos!=std::string_view::npos){
            if(out.size()>=10000) throw std::length_error("too many hits");
            out.push_back({path,line.row,pos+1,std::string(bytes)});
        }
    };
    if(rare) for(auto id:*rare) check(id);
    else for(std::size_t i=0;i<lines_.size();++i) check(i);
    return out;
}

Impact trace_changes(const Documents& base,const Documents& next,const std::vector<Fact>& facts){
    if(facts.empty() || facts.size()>4096) throw std::invalid_argument("fact count");
    std::vector<Claim> claims;
    std::vector<Observation> old_obs,new_obs;
    Heads heads;
    std::map<std::string,std::string> old_hash,new_hash;
    const auto derived=Sha256::hash_hex("ptah/derived/v1");
    std::size_t edges=0;
    for(const auto& fact:facts){
        edges+=fact.dependencies.size()+fact.uses.size()+fact.tests.size();
        if(edges>32768) throw std::length_error("too many edges");
        const auto& path=fact.path;
        if(path.empty() && fact.dependencies.empty()) throw std::invalid_argument("unanchored fact");
        if(!path.empty() && !base.contains(path)) throw std::invalid_argument("baseline evidence missing");
        for(const auto& [who,run]:fact.uses)
            if(who.empty() || run.empty()) throw std::invalid_argument("incomplete use record");
        if(fact.tests.contains("")) throw std::invalid_argument("empty test");
        if(!path.empty() && !old_hash.contains(path)){
            old_hash.emplace(path,fingerprint(base.at(path)));
            if(next.contains(path)) new_hash.emplace(path,fingerprint(next.at(path)));
        }
        const auto& expected=path.empty()?derived:old_hash.at(path);
        Key key{fact.id,"read",path.empty()?"derived":"blob:"+path};
        // One immutable reference version. Re-evidence compares candidate
        // bytes to that same claim, without invalidating unrelated claims.
        heads.emplace(key,Head{1});
        claims.push_back({fact.id,key,"digest",TypedValue{expected},fact.dependencies});
        observe(old_obs,key,expected);
        if(path.empty() || new_hash.contains(path))
            observe(new_obs,key,path.empty()?derived:new_hash.at(path));
    }
    VerificationPlan plan(std::move(claims));
    Impact out;
    out.before=plan.refresh(heads,old_obs).report;
    auto delta=plan.refresh(heads,new_obs);
    out.after=std::move(delta.report);
    out.invalidated=std::move(delta.invalidated);
    out.evaluated=std::move(delta.evaluated);
    std::size_t expanded=0;
    for(const auto& fact:facts){
        const auto& id=fact.id;
        if(out.before.at(id).verdict!=Verdict::verified) throw std::logic_error("unverified baseline");
        if(!out.invalidated.contains(id)) continue;
        auto& why=out.causes[id];
        if(!fact.path.empty() && (!new_hash.contains(fact.path) ||
                new_hash.at(fact.path)!=old_hash.at(fact.path))) why.insert(fact.path);
        for(const auto& dep:fact.dependencies){
            if(!out.invalidated.contains(dep)) continue;
            const auto& upstream=out.causes.at(dep);
            why.insert(upstream.begin(),upstream.end());
        }
        for(const auto& path:why){
            expanded+=path.size()+8;
            if(expanded>8*1024*1024) throw std::length_error("impact report too large");
        }
        if(why.empty()) throw std::logic_error("no cause for invalidation");
        out.uses.insert(fact.uses.begin(),fact.uses.end());
        out.rerun.insert(fact.tests.begin(),fact.tests.end());
        if(fact.tests.empty()) out.uncovered.insert(id);
    }
    for(const auto& [path,doc]:base)
        if(!old_hash.contains(path) && (!next.contains(path) || next.at(path)!=doc)) out.unmapped.insert(path);
    for(const auto& [path,doc]:next)
        if(!base.contains(path)) out.unmapped.insert(path);
    return out;
}

FactJournal::FactJournal(Documents baseline):baseline_(std::move(baseline)){
    if(baseline_.empty() || baseline_.size()>4096 || baseline_.contains(""))
        throw std::invalid_argument("invalid journal baseline");
    for(const auto& [path,doc]:baseline_){
        const auto id="file:"+path;
        positions_.emplace(id,facts_.size());
        facts_.push_back({id,path,{},{},{}});
    }
}

void FactJournal::begin(std::string consumer,std::string run,std::string test){
    active_=false;
    if(consumer.empty() || run.empty() || !seen_.emplace(consumer,run).second)
        throw std::invalid_argument("invalid or reused invocation");
    current_={std::move(consumer),std::move(run)};
    test_=std::move(test);
    reads_.clear();
    active_=true;
}

std::string FactJournal::read(const std::string& id){
    if(!active_) throw std::invalid_argument("start a run first");
    if(!positions_.contains(id)){
        active_=false; // never derive from an incomplete set of inputs
        throw std::invalid_argument("unknown fact");
    }
    auto& fact=facts_.at(positions_.at(id));
    reads_.insert(id);
    fact.uses.insert(current_);
    if(!test_.empty()) fact.tests.insert(test_);
    return fact.path.empty()?outputs_.at(id):baseline_.at(fact.path).bytes;
}

void FactJournal::derive(const std::string& name,std::string value){
    const auto id="derived:"+name;
    if(!active_ || name.empty() || reads_.empty() || positions_.contains(id))
        throw std::invalid_argument("invalid derivation");
    if(facts_.size()>=4096) throw std::length_error("journal full");
    active_=false;
    positions_.emplace(id,facts_.size());
    outputs_.emplace(id,std::move(value));
    facts_.push_back({id,"",{reads_.begin(),reads_.end()},{},{}});
}

Impact FactJournal::impact(const Documents& candidate) const {
    return trace_changes(baseline_,candidate,facts_);
}
} // namespace adi::ptah
