#include "adi/workspace.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <barrier>
#include <iostream>
#include <stdexcept>
#include <thread>
using namespace adi::ptah;

static void require(bool ok) {
    if (!ok) throw std::logic_error("workspace invariant violated");
}
static Documents docs(std::string s) { return {{"file.cpp", {std::move(s)}}}; }
static const WorkspaceKey agent{"repo", "agent"};
static const WorkspaceKey peer{"repo", "peer"};

int main() {
    // Replay both actors' read and publish events in every legal order.
    std::array<int, 4> steps{0,1,2,3};
    int schedules=0, stale=0;
    do {
        if (std::find(steps.begin(),steps.end(),0)>std::find(steps.begin(),steps.end(),1) ||
            std::find(steps.begin(),steps.end(),2)>std::find(steps.begin(),steps.end(),3)) continue;
        WorkspaceIndex idx;
        auto initial=idx.publish(agent, {}, "r0", docs("old"));
        require(initial && idx.fork_view(peer,agent,initial));
        WorkspaceIndex::View read[2];
        int count=0, model=0, observed[2]={};
        std::string expected="r0";
        for (int step:steps) {
            int id=step/2;
            if (step%2==0) {
                read[id]=idx.pin(agent);
                observed[id]=model;
            } else {
                auto rev=id?"right":"left";
                auto next=idx.publish(agent,read[id],rev,docs(rev));
                require(bool(next)==(observed[id]==model));
                if (next) {expected=rev; ++count; ++model;}
                else ++stale;
            }
            require(idx.pin(agent)->revision()==expected);
            require(idx.pin(peer)->find("old").matches.size()==1);
        }
        require(count>=1 && idx.pin(peer)!=initial && idx.pin(peer)->shares_index(*initial));
        ++schedules;
    } while(std::next_permutation(steps.begin(),steps.end()));
    require(schedules==6 && stale==4);
    WorkspaceIndex idx;
    auto base=idx.publish(agent, {}, "base",docs("original"));
    require(base && !idx.fork_view({"elsewhere","peer"},agent,base));
    require(idx.fork_view(peer,agent,base));
    require(!idx.fork_view(peer,agent,base));
    require(!idx.publish(agent,{},"collision",docs("collision")));
    require(!idx.pin({"elsewhere","agent"}));
    auto prior=idx.pin(peer);
    auto changed=idx.publish(peer,prior,"dirty",docs("changed"));
    require(changed && !idx.erase(peer,prior));
    require(!idx.publish(agent,changed,"wrong",docs("wrong")));
    require(idx.erase(peer,changed) && !idx.pin(peer));
    require(idx.fork_view(peer,agent,base));
    require(!idx.publish(peer,changed,"stale",docs("stale")));
    require(idx.pin(peer)->find("original").matches.size()==1);
    require(!idx.fork_view({"repo","late"},peer,prior));
    require(!idx.publish(peer,prior,"aba",docs("wrong")));
    std::atomic<int> winners{0};
    std::barrier start(9);
    std::vector<std::jthread> workers;
    for(int i=0;i<8;++i) workers.emplace_back([&,i] {
        start.arrive_and_wait();
        auto name="r"+std::to_string(i);
        if(idx.publish(agent,base,name,docs(name)))++winners;
        require(base->find("original").matches.size()==1);
    });
    start.arrive_and_wait();
    workers.clear();
    require(winners==1 && idx.pin(agent)->find("original").matches.empty());
    require(idx.pin(peer)->find("original").matches.size()==1);
    std::cout<<"6 schedules, 4 stale writes refused, 1/8 concurrent winners\n";
}
