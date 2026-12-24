#include "adi/persistent.hpp"
#include "adi/simulation.hpp"
#include <filesystem>
#include <random>
#include <iostream>
using namespace adi::ptah;
void require(bool ok){if(!ok)throw std::logic_error("invariant");}
int main(){
    auto dir=std::filesystem::temp_directory_path()/("ptah-test-"+std::to_string(std::random_device{}()));
    require(std::filesystem::create_directory(dir));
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
    std::filesystem::remove_all(dir);
    std::cout<<"restart, rollback, isolation, six schedules and four stale rejections passed\n";
}
