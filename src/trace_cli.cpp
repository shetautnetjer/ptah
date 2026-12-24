#include "adi/json.hpp"
#include "adi/trace.hpp"
#include "adi/sha256.hpp"
#include <git2.h>
#include <cctype>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>

namespace {
using namespace adi;
using namespace adi::ptah;

void require(bool ok,const char* error){
    if(!ok) throw std::runtime_error(error);
}
template<class T,auto Free>
using Handle=std::unique_ptr<T,decltype(Free)>;

struct Git {
    Git(){ require(git_libgit2_init()>0,"Git initialization"); }
    ~Git(){ git_libgit2_shutdown(); }
};

bool utf8(std::string_view text){
    for(std::size_t i=0;i<text.size();){
        auto c=static_cast<unsigned char>(text[i++]);
        if(c<128) continue;
        if(c<194 || c>244) return false;
        unsigned count=c<224?1:c<240?2:3;
        if(text.size()-i<count) return false;
        auto first=static_cast<unsigned char>(text[i]);
        if((c==224 && first<160) || (c==237 && first>=160) ||
           (c==240 && first<144) || (c==244 && first>=144)) return false;
        while(count--) if((text[i++]&192)!=128) return false;
    }
    return true;
}

struct Snapshot {
    Documents docs;
    JsonArray excluded;
    std::size_t count{},size{};
    void visit(git_repository* repo,git_tree* tree,const std::string& prefix,unsigned depth){
        require(depth<=64,"tree too deep");
        for(std::size_t i=0;i<git_tree_entrycount(tree);++i){
            require(++count<=16384,"tree too large");
            auto entry=git_tree_entry_byindex(tree,i);
            require(entry!=nullptr,"missing entry");
            std::string path=prefix+git_tree_entry_name(entry);
            require(path.size()<=1024 && utf8(path),"bad path");
            const auto id=git_tree_entry_id(entry);
            const auto mode=git_tree_entry_filemode(entry);
            if(mode==GIT_FILEMODE_TREE){
                git_tree* raw=nullptr;
                require(!git_tree_lookup(&raw,repo,id),"missing subtree");
                Handle<git_tree,git_tree_free> sub(raw,git_tree_free);
                visit(repo,sub.get(),path+"/",depth+1);
                continue;
            }
            require(mode!=GIT_FILEMODE_COMMIT,"submodules require separate evidence");
            git_blob* raw=nullptr;
            require(!git_blob_lookup(&raw,repo,id),"missing blob");
            Handle<git_blob,git_blob_free> blob(raw,git_blob_free);
            auto n=git_blob_rawsize(raw);
            require(n<=16*1024*1024-size,"snapshot too large");
            size+=n;
            Document doc;
            require(mode==GIT_FILEMODE_BLOB || mode==GIT_FILEMODE_BLOB_EXECUTABLE ||
                    mode==GIT_FILEMODE_LINK,"unexpected entry mode");
            doc.mode=mode==GIT_FILEMODE_LINK?"120000":mode==GIT_FILEMODE_BLOB?"100644":"100755";
            if(n) doc.bytes.assign(static_cast<const char*>(git_blob_rawcontent(raw)),n);
            require(docs.emplace(path,std::move(doc)).second,"duplicate path");
            const auto& bytes=docs.at(path).bytes;
            if(mode==GIT_FILEMODE_LINK || bytes.find('\0')!=std::string::npos || !utf8(bytes))
                excluded.emplace_back(path);
        }
    }
    Snapshot(git_repository* repo,const std::string& sha){
        git_oid id{};
        require(sha.size()==40 && sha.find_first_not_of("0123456789abcdef")==std::string::npos &&
                git_oid_fromstr(&id,sha.c_str())==0,"full SHA-1 commit ID required");
        git_commit* raw=nullptr;
        require(!git_commit_lookup(&raw,repo,&id),"commit unavailable");
        Handle<git_commit,git_commit_free> commit(raw,git_commit_free);
        git_tree* root=nullptr;
        require(!git_commit_tree(&root,raw),"commit tree unavailable");
        Handle<git_tree,git_tree_free> tree(root,git_tree_free);
        visit(repo,tree.get(),"",0);
    }
};

std::vector<Fact> parse(const std::string& path,const std::string& seal,const std::string& base){
    std::ifstream in(path,std::ios::binary);
    require(bool(in),"missing ledger");
    std::string bytes;
    char c;
    while(in.get(c)){
        require(bytes.size()<1024*1024 && c!='\0',"invalid ledger length or byte");
        bytes+=c;
    }
    require(in.eof() && utf8(bytes) && Sha256::hash_hex(bytes)==seal,"ledger digest mismatch");
    std::istringstream file(bytes);
    std::string line;
    require(std::getline(file,line) && line=="trace 1 "+base,"wrong ledger baseline");
    std::vector<Fact> facts;
    std::map<std::string,std::size_t> ids;
    while(std::getline(file,line)){
        if(line.empty() || line.front()=='#') continue;
        std::istringstream row(line);
        std::string op,id,arg,run,junk;
        require(bool(row>>op>>id>>std::ws),"expected ledger key");
        const bool quoted=row.peek()=='"';
        require(bool(row>>std::quoted(arg)) && id.size()<=128 &&
                !arg.empty() && arg.size()<=1024,"expected ledger record");
        if(op=="fact"){
            require(ids.emplace(id,facts.size()).second,"duplicate fact");
            facts.push_back({id,!quoted && arg=="-"?"":arg,{},{},{}});
        }else{
            require(ids.contains(id),"unknown fact");
            auto& f=facts.at(ids.at(id));
            if(op=="needs") f.dependencies.push_back(arg);
            else if(op=="use"){
                require(std::isspace(row.peek()) && row>>run && run.size()<=256 && f.uses.emplace(arg,run).second,"invalid use");
            }else if(op=="test") require(f.tests.insert(arg).second,"duplicate test");
            else throw std::runtime_error("unknown ledger record");
        }
        require(!(row>>junk),"unexpected trailing field");
    }
    return facts;
}

JsonArray strings(const auto& entries){
    JsonArray out;
    for(const auto& item:entries) out.emplace_back(item);
    return out;
}
JsonArray consumers(const auto& uses){
    JsonArray out;
    for(const auto& [who,run]:uses) out.emplace_back(JsonObject{{"consumer",who},{"run",run}});
    return out;
}

JsonObject impact(git_repository* repo,const std::string& base,const std::string& head,
                  const std::string& path,const std::string& seal){
    auto facts=parse(path,seal,base);
    Snapshot a(repo,base),b(repo,head);
    auto impact=trace_changes(a.docs,b.docs,facts);
    JsonArray affected,retained;
    for(auto& f:facts){
        if(!impact.invalidated.contains(f.id)){
            retained.emplace_back(f.id);
            continue;
        }
        JsonArray via;
        for(auto& dep:f.dependencies) if(impact.invalidated.contains(dep)) via.emplace_back(dep);
        const auto& after=impact.after.at(f.id);
        affected.emplace_back(JsonObject{{"fact",f.id},{"source",f.path},
            {"previous_receipt",impact.before.at(f.id).receipt},{"reason",after.reason},
            {"via",via},{"changed_paths",strings(impact.causes.at(f.id))},
            {"uses",consumers(f.uses)},{"tests",strings(f.tests)}});
    }
    return {{"base",base},{"head",head},{"ledger_sha256",seal},
        {"invalidated",std::move(affected)},{"retained",std::move(retained)},
        {"reevaluated",strings(impact.evaluated)},{"consumers",consumers(impact.uses)},
        {"rerun",strings(impact.rerun)},{"unmapped_paths",strings(impact.unmapped)},
        {"affected_without_tests",strings(impact.uncovered)},
        {"coverage_gap",!impact.unmapped.empty() || !impact.uncovered.empty()}};
}

JsonObject search(git_repository* repo,const std::string& sha,int count,char** args){
    require(count<=32,"too many queries");
    Snapshot snapshot(repo,sha);
    for(const auto& excluded:snapshot.excluded) snapshot.docs.erase(*excluded.as_string());
    LiteralIndex index(std::move(snapshot.docs));
    JsonArray results;
    std::size_t size=0;
    for(int i=0;i<count;++i){
        require(utf8(args[i]),"invalid query");
        JsonArray matches;
        for(const auto& hit:index.find(args[i])){
            size+=hit.text.size()+hit.path.size()+80;
            require(size<=16*1024*1024,"output too large");
            matches.emplace_back(JsonObject{{"path",hit.path},{"line",std::uint64_t(hit.line)},
                {"column",std::uint64_t(hit.column)},{"text",hit.text}});
        }
        results.emplace_back(JsonObject{{"query",args[i]},{"matches",std::move(matches)}});
    }
    return {{"commit",sha},{"excluded",std::move(snapshot.excluded)},{"results",std::move(results)}};
}
} // namespace

int main(int argc,char** argv) try {
    require(argc>=5,"usage: ptah-trace find REPO COMMIT LITERAL... | impact REPO BASE HEAD LEDGER SHA256");
    Git init;
    git_repository* raw=nullptr;
    require(!git_repository_open(&raw,argv[2]),"repository unavailable");
    Handle<git_repository,git_repository_free> repo(raw,git_repository_free);
    std::string cmd=argv[1];
    adi::JsonObject out;
    if(cmd=="find") out=search(raw,argv[3],argc-4,argv+4);
    else if(cmd=="impact" && argc==7) out=impact(raw,argv[3],argv[4],argv[5],argv[6]);
    else throw std::invalid_argument("invalid command or arguments");
    auto body=adi::JsonValue(std::move(out)).dump();
    std::cout<<"{\"report_sha256\":\""<<adi::Sha256::hash_hex(body)<<"\",\"report\":"<<body<<"}\n";
    return std::cout.flush()?0:1;
} catch(const std::exception& e){
    std::cerr<<"Withheld: "<<e.what()<<"\n";
    return 1;
}
