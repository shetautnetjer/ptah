#include "adi/trace.hpp"
#include <random>
#include <stdexcept>
using namespace adi::ptah;

static void expect(bool ok){
    if(!ok) throw std::logic_error("native trace mismatch");
}

static void reject(const auto& run){
    try { run(); }
    catch(const std::invalid_argument&){ return; }
    throw std::logic_error("invalid input accepted");
}

int main(){
    Documents docs{{"a",{"first\n\nneedle needle\nlast"}},{"b",{"needle\r\n"}},
                   {"bin",{std::string("needle\0",7)}}};
    LiteralIndex index(docs);
    auto result=index.find("needle");
    expect(result.size()==2 && result[0].path=="a" && result[0].line==3 &&
           result[0].column==1 && result[1].path=="b" && result[1].text=="needle");
    expect(index.find("st").size()==2);
    expect(index.find("dle").at(0).column==4);
    reject([&]{(void)index.find("");});
    reject([&]{(void)index.find("a\nb");});
    std::mt19937 rng(21);
    std::string text;
    std::vector<std::string> lines;
    for(unsigned row=0;row<180;++row){
        std::string line;
        for(unsigned i=0;i<72;++i) line+=static_cast<char>('a'+rng()%12);
        text+=line+"\n";
        lines.push_back(line);
    }
    LiteralIndex random(Documents{{"fixture",{text}}});
    for(int i=0;i<500;++i){
        auto q=lines[rng()%lines.size()].substr(rng()%64,1+rng()%9);
        if(i%5==0) q+="X";
        auto found=random.find(q);
        std::size_t count=0;
        for(std::size_t n=0;n<lines.size();++n){
            auto pos=lines[n].find(q);
            if(pos==std::string::npos) continue;
            expect(found.at(count).line==n+1 && found[count].column==pos+1 && found[count].text==lines[n]);
            ++count;
        }
        expect(count==found.size());
    }

    const std::vector<Fact> facts{
        {"root","a",{},{{"sdk","run1"}},{"contract"}},
        {"reader","b",{"root"},{{"worker","run2"}},{"smoke"}},
        {"policy","",{"root","reader"},{{"worker","run2"}},{"smoke","policy"}},
        {"stable","bin",{},{},{"other"}}};
    auto same=trace_changes(docs,docs,facts);
    expect(same.invalidated.empty() && same.evaluated.empty() && same.rerun.empty());
    auto changed=docs;
    changed["a"].bytes="different";
    auto update=trace_changes(docs,changed,facts);
    expect(update.invalidated==std::set<std::string>{"root","reader","policy"});
    expect(update.evaluated==update.invalidated && update.uses.size()==2);
    expect(update.rerun==std::set<std::string>{"contract","smoke","policy"});
    expect(update.after.at("reader").reason=="unverified_dependency");
    expect(update.before.at("stable").receipt==update.after.at("stable").receipt);
    changed.erase("b");
    changed["c"]=docs.at("b");
    auto removed=trace_changes(docs,changed,facts);
    expect(removed.causes.at("policy")==std::set<std::string>{"a","b"});
    expect(removed.unmapped==std::set<std::string>{"c"});
    changed=docs;
    changed.at("a").mode="100755";
    expect(trace_changes(docs,changed,facts).invalidated==update.invalidated);
    auto bad=facts;
    bad.front().dependencies={"reader"};
    reject([&]{(void)trace_changes(docs,docs,bad);});
    bad=facts;
    bad.front().path="absent";
    reject([&]{(void)trace_changes(docs,docs,bad);});
    bad=facts;
    bad.push_back(facts.front());
    reject([&]{(void)trace_changes(docs,docs,bad);});
    FactJournal journal(docs);
    reject([&]{ (void)journal.read("file:a"); });
    journal.begin("builder","build-1");
    auto first=journal.read("file:a");
    expect(journal.read("file:a")==first);
    journal.derive("summary",first.substr(0,5));
    journal.begin("reviewer","review-1","summary_test");
    expect(journal.read("derived:summary")=="first");
    journal.begin("other","other-1","independent");
    (void)journal.read("file:b");
    auto update_docs=docs;
    update_docs.at("a").bytes="replacement";
    auto observed=journal.impact(update_docs);
    expect(observed.invalidated==std::set<std::string>{"file:a","derived:summary"});
    expect(observed.uses.size()==2 && observed.uses.contains({"builder","build-1"}) &&
           observed.uses.contains({"reviewer","review-1"}));
    expect(observed.rerun==std::set<std::string>{"summary_test"});
    expect(journal.impact(docs).invalidated.empty());
    reject([&]{ journal.begin("builder","build-1"); });
    reject([&]{ journal.begin("","run"); });
    journal.begin("builder","build-2");
    reject([&]{ journal.derive("empty",""); });
    (void)journal.read("file:b");
    reject([&]{ (void)journal.read("file:missing"); });
    reject([&]{ journal.derive("incomplete",""); });
    journal.begin("builder","build-3");
    (void)journal.read("file:b");
    reject([&]{ journal.derive("summary","overwrite"); });

}
