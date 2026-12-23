#if !defined(__linux__) || !defined(__x86_64__)
#error "owned binary fixture requires x86-64 Linux SysV ABI"
#endif
#include "adi/ptah.hpp"
#include "adi/sha256.hpp"
#include <charconv>
#include <iostream>
#include <string_view>

using namespace adi;
using namespace adi::ptah;

bool digest_text(std::string_view s){
    if(s.size()!=64)return false;
    for(char c:s)if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))return false;
    return true;
}
int main(int argc,char** argv){
    if(argc!=11)return 2; // binary, disassembly, candidate, build context, function, arg0,arg1,expected,observed,revision
    for(int i=1;i<=4;i++)if(!digest_text(argv[i]))return 2;
    const std::string_view fn=argv[5];
    if(fn!="f0"&&fn!="f1"&&fn!="f2"&&fn!="f3")return 2;
    std::uint32_t n[5]{};
    for(int i=6;i<=10;i++){std::string_view t=argv[i];auto [end,err]=std::from_chars(t.data(),t.data()+t.size(),n[i-6]);if(err!=std::errc{}||end!=t.data()+t.size()||std::to_string(n[i-6])!=t)return 2;}
    // Domain-separated, length-prefixed artifact and input identity.
    Sha256 h;
    auto add=[&](std::string_view s){h.update(std::to_string(s.size())+"#");h.update(s);};
    add("ptah-reverse-fixture/v1");
    for(int i=1;i<=7;i++)add(argv[i]);
    auto subject=h.hex_digest();
    Key key{subject,"read","owned-fixture-runner"};
    Claim c{"semantic-output", key, "output",TypedValue{std::int64_t(n[2]),"u32",0},{}};
    Observation o;
    o.subject_id=subject;o.permission_scope=key.scope;o.provenance.source=key.source;
    o.provenance.revision=std::to_string(n[4]);o.uncertainty.abstained=false;
    // The local caller must authenticate artifact bytes and runner output before this trust boundary.
    o.provenance.content_sha256=Sha256::hash_hex(subject+":"+std::to_string(n[3]));
    o.fields["output"]=TypedValue{std::int64_t(n[3]),"u32",0};
    auto finding=verify({c},Heads{{key,Head{2}}},{o}).at(c.id);
    std::string verdict=finding.verdict==Verdict::verified?"verified":finding.verdict==Verdict::refuted?"refuted":"defer";
    std::cout<<verdict<<" "<<(finding.receipt.empty()?"-":finding.receipt)<<" "<<subject<<"\n";
}
