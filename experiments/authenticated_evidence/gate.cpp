// Prototype: verifier receives trusted host challenge and pinned independent role keys.
#include "adi/ptah.hpp"
#include "adi/sha256.hpp"
#include <openssl/evp.h>
#include <array>
#include <charconv>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

using namespace adi;
using namespace adi::ptah;
namespace {
bool hex(std::string_view s,size_t len) {
    if(s.size()!=len)return false;
    for(char c:s)if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))return false;
    return true;
}
std::optional<uint32_t> u32(std::string_view s) {
    uint32_t x{};auto [end,ec]=std::from_chars(s.data(),s.data()+s.size(),x);
    if(ec!=std::errc{}||end!=s.data()+s.size()||std::to_string(x)!=s)return {};
    return x;
}
std::optional<std::string> bounded_read(const char* path,size_t limit) {
    std::ifstream f(path,std::ios::binary);if(!f)return {};
    std::string bytes(limit+1,'\0');f.read(bytes.data(),static_cast<std::streamsize>(bytes.size()));
    if(f.bad()||!f.eof()||f.gcount()>static_cast<std::streamsize>(limit))return {};
    bytes.resize(static_cast<size_t>(f.gcount()));return bytes;
}
bool signature(std::string_view key,std::string_view msg,std::string_view sig) {
    if(!hex(key,64)||sig.size()!=64)return false;
    std::array<unsigned char,32> raw{};
    for(size_t i=0;i<raw.size();++i) {
        unsigned n{};auto s=key.substr(i*2,2);auto [end,err]=std::from_chars(s.data(),s.data()+2,n,16);
        if(err!=std::errc{}||end!=s.data()+2)return false;
        raw[i]=static_cast<unsigned char>(n);
    }
    std::unique_ptr<EVP_PKEY,decltype(&EVP_PKEY_free)> p(EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519,nullptr,raw.data(),raw.size()),&EVP_PKEY_free);
    std::unique_ptr<EVP_MD_CTX,decltype(&EVP_MD_CTX_free)> ctx(EVP_MD_CTX_new(),&EVP_MD_CTX_free);
    return p&&ctx&&EVP_DigestVerifyInit(ctx.get(),nullptr,nullptr,nullptr,p.get())==1
        &&EVP_DigestVerify(ctx.get(),reinterpret_cast<const unsigned char*>(sig.data()),sig.size(),reinterpret_cast<const unsigned char*>(msg.data()),msg.size())==1;
}
struct Witness { uint32_t value;std::string digest; };
std::optional<Witness> witness(std::string_view role,std::string_view context,std::string_view pin,const char* msg_path,const char* sig_path) {
    auto msg=bounded_read(msg_path,512),sig=bounded_read(sig_path,64);
    if(!msg||!sig||!signature(pin,*msg,*sig))return {};
    std::string prefix="ptah-witness-v1\n"+std::string(role)+"\n"+std::string(context);
    if(!msg->starts_with(prefix))return {};
    std::string_view suffix(*msg);suffix.remove_prefix(prefix.size());
    auto nl=suffix.find('\n');if(nl==std::string_view::npos)return {};
    auto x=u32(suffix.substr(0,nl));suffix.remove_prefix(nl+1);
    if(!x||suffix.size()!=65||suffix.back()!='\n'||!hex(suffix.substr(0,64),64))return {};
    return Witness{*x,Sha256::hash_hex(*msg)};
}
int defer(){std::cout<<"defer -\n";return 0;}
}
int main(int argc,char** argv) {
    if(argc!=13)return defer();
    std::string_view nonce=argv[1],artifact=argv[2],gpin=argv[7],npin=argv[8];
    auto revision=u32(argv[3]),a=u32(argv[4]),b=u32(argv[5]),pred=u32(argv[6]);
    if(!hex(nonce,32)||!hex(artifact,64)||!revision||*revision==0||!a||!b||!pred||!hex(gpin,64)||!hex(npin,64)||gpin==npin)return defer();
    std::string context;
    for(int i=1;i<=5;i++){context+=argv[i];context+="\n";}
    auto g=witness("gdb",context,gpin,argv[9],argv[10]);
    auto n=witness("native",context,npin,argv[11],argv[12]);
    if(!g||!n||g->value!=n->value)return defer();
    std::string subject=Sha256::hash_hex("ptah-authenticated-pair/v1\n"+context+std::string(gpin)+"\n"+std::string(npin)+"\n"+g->digest+"\n"+n->digest);
    Key k{subject,"read","trusted-two-witness-policy"};
    Claim c{"observed-output",k,"output",TypedValue{std::int64_t(*pred),"u32",0},{}};
    Observation o;o.subject_id=subject;o.permission_scope=k.scope;o.provenance.source=k.source;
    o.uncertainty.abstained=false;o.provenance.revision=std::to_string(*revision);o.provenance.content_sha256=Sha256::hash_hex(subject+":"+std::to_string(g->value));
    o.fields["output"]=TypedValue{std::int64_t(g->value),"u32",0};
    auto verdict=verify({c},Heads{{k,Head{*revision}}},{o}).at(c.id);
    if(verdict.verdict==Verdict::deferred)return defer();
    std::cout<<(verdict.verdict==Verdict::verified?"verified":"refuted")<<" "<<(verdict.receipt.empty()?"-":verdict.receipt)<<"\n";
}
