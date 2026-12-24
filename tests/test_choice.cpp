#include "adi/replay_choice.hpp"
#include <stdexcept>
using namespace adi::ptah;
int main(){
    const Checkpoint base{1,"registry",{{"x","a"},{"y","b"}}};
    const Checkpoint same{2,"registry",{{"y","b"},{"x","a"}}};
    const Checkpoint other{2,"registry",{{"x","c"},{"y","b"}}};
    using Options=std::map<std::string,Checkpoint>;
    auto check=[&](Options options,ChoiceStatus status=ChoiceStatus::incomplete,std::string name={}){
        auto r=choose_replay(base,{"A","B"},options,2);
        if(r.status!=status || r.candidate!=name) throw std::logic_error("invalid replay choice");
    };
    check({{"A",same},{"B",other}},ChoiceStatus::unique,"A");
    check({{"A",other},{"B",same}},ChoiceStatus::unique,"B");
    check({{"A",other},{"B",other}},ChoiceStatus::no_match);
    check({{"A",same},{"B",same}},ChoiceStatus::ambiguous);
    check({{"A",same}});
    check({{"A",same},{"C",other}});
    check({{"A",same},{"B",base}});
    check({{"A",same},{"B",{2,"other",other.records}}});
    check({{"A",same},{"B",{2,"registry",{{"x","c"}}}}});
    check({{"A",same},{"B",{2,"registry",{{"x","c"},{"x","a"}}}}});
    check({{"A",same},{"B",{2,"registry",{{"x","c"},{"y","b"},{"z","c"}}}}});
    check({{"A",same},{"B",{2,"registry",{{"x","c"},{"y",""}}}}});
}
