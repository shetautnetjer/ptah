#include "adi/persistent.hpp"
#include "adi/simulation.hpp"
#include <filesystem>
#include <random>
#include <iostream>
using namespace adi::ptah;
void require(bool ok){if(!ok)throw std::logic_error("invariant");}
struct TestDirectory {
    std::filesystem::path path;
    explicit TestDirectory(std::filesystem::path p):path(std::move(p)){
        require(std::filesystem::create_directory(path));
    }
    TestDirectory(const TestDirectory&)=delete;
    ~TestDirectory(){
        std::error_code ec;
        std::filesystem::remove_all(path,ec);
    }
};
int main() try {
    auto dir=std::filesystem::temp_directory_path()/("ptah-test-"+std::to_string(std::random_device{}()));
    TestDirectory guard(dir);
    auto nested=dir/"cleanup";
    try { TestDirectory temp(nested); throw std::logic_error("test unwind"); }
    catch(const std::logic_error&){require(!std::filesystem::exists(nested));}
    {
        PersistentIndex index(":memory:");
        WorkspaceKey left{"repo","left"},right{"repo","right"};
        require(index.replace(left,"","one",{{"a",{"alphaX"}}}));
        require(index.replace(right,"","one",{{"b",{"betaY"}}}));
        for(int round=0;round<3;++round){
            require(index.find(left,"one","alpha").size()==1);
            require(index.find(right,"one","alpha").empty());
            require(index.find(right,"one","Y").size()==1);
            bool rejected=false;
            try{index.find(left,"one",std::string("x\0",2));}
            catch(const std::invalid_argument&){rejected=true;}
            require(rejected && index.find(left,"one","X").size()==1);
            rejected=false;
            try{index.find(right,"stale","beta");}
            catch(const std::runtime_error&){rejected=true;}
            require(rejected && index.find(right,"one","beta").size()==1);
        }
        require(index.replace(left,"one","two",{{"c",{"gammaZ"}}}));
        require(index.find(left,"two","alpha").empty());
        require(index.find(left,"two","gamma").size()==1);
    }
    auto path=(dir/"state.db").string();
    for(const auto& invalid : {std::string{},path+std::string("\0other",6)}){
        bool rejected=false;
        try{PersistentIndex invalid_db(invalid);}
        catch(const std::invalid_argument&){rejected=true;}
        require(rejected && !std::filesystem::exists(path));
    }
    WorkspaceKey k{"repo","A"}, b{"repo","B"};
    Documents d{{"a",{"first\nneedle and \"q\"\né"}}};
    {
        PersistentIndex db(path);
        require(db.replace(k,"","1",d)&&db.replace(b,"","1",d));
    }
    {
        PersistentIndex db(path),other(path);
        auto hits=db.find(k,"1","needle");
        require(hits.size()==1&&hits.front().line==2&&hits.front().column==1);
        require(db.find(k,"1","NEEDLE").empty()&&db.find(k,"1","é").size()==1);
        require(db.find(k,"1","\"q\"").size()==1);
        bool failed=false;
        try{db.replace(k,"1","2",{{"bad",{std::string("x\0y",3)}}});}
        catch(const std::invalid_argument&){failed=true;}
        require(failed&&db.find(k,"1","first").size()==1);
        require(other.replace(k,"1","2",{}));
        require(!db.replace(k,"1","3",d)&&!db.replace(k,"2","1",d));
        require(db.find(k,"2","first").empty()&&db.find(b,"1","first").size()==1);
        failed=false;
        try{db.find(k,"1","first");}catch(const std::runtime_error&){failed=true;}
        require(failed);
        WorkspaceKey mixed{"repo","mixed"};
        Documents files{{"text",{"first\r\nsecond\r\nlast\r"}},
                        {"bin",{std::string("first\0x",7)}}};
        auto update=db.replace_text(mixed,"","a",files);
        require(update.published && update.excluded==std::vector<std::string>{"bin"});
        LiteralIndex memory(files);
        for(auto query:{"first","second","\r","last\r","first\r","x"}){
            auto left=memory.find(query),right=db.find(mixed,"a",query);
            require(left.size()==right.size());
            for(std::size_t i=0;i<left.size();++i)
                require(left[i].path==right[i].path && left[i].line==right[i].line &&
                        left[i].column==right[i].column && left[i].text==right[i].text);
        }
        require(!db.replace_text(mixed,"","b",files).published);
        require(db.find(mixed,"a","first").size()==1);
        int schedules=0, stale=0;
        require(simulate({2,2},6,[&](const auto& steps){
            WorkspaceKey key{"simulation",std::to_string(++schedules)};
            require(db.replace(key,"","start",d));
            std::string rev="start",seen[2];
            for(auto id:steps){
                auto& worker=id?db:other;
                if(seen[id].empty()){
                    seen[id]=rev;
                    require(worker.find(key,rev,"first").size()==1);
                }else{
                    auto next=std::to_string(id);
                    bool accepted=worker.replace(key,seen[id],next,d);
                    require(accepted==(seen[id]==rev));
                    if(accepted)rev=next;else ++stale;
                }
            }
            return true;
        }));
        require(schedules==6&&stale==4);
        require(!simulate({1,1},2,[](const auto& v){return v.front()==0;}));
        failed=false;
        try{simulate({1,1},1,[](const auto&){return true;});}catch(const std::length_error&){failed=true;}
        require(failed);
    }

    std::cout<<"restart, rollback, isolation, six schedules and four stale rejections passed\n";
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
