#include "adi/inventory.hpp"
#include "adi/checkpoint.hpp"
#include "adi/ptah.hpp"
#include "adi/sha256.hpp"
#include <algorithm>
#include <charconv>
#include <cctype>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
using namespace adi;using namespace adi::ptah;
enum class Type {I64,Bool,Text};
struct Value {Type type;std::optional<TypedValue> v;std::set<std::string> deps;};
struct Ins {std::vector<std::string> t;size_t line;};
using Rows=std::vector<Ins>;
void need(bool yes,const std::string&msg){if(!yes)throw std::runtime_error(msg);}
bool name(const std::string&s){if(s.empty()||s.size()>128||s.starts_with("__")||!(std::isalpha((unsigned char)s[0])||s[0]=='_'))return false;return std::all_of(s.begin(),s.end(),[](unsigned char c){return std::isalnum(c)||c=='_'||c=='.'||c=='-';});}
bool symbol(const std::string& s){
    static const std::set<std::string> reserved{"true","false","ptah","observe","let","verify","emit","yield","after","i64","bool","text","head","obs"};
    return name(s)&&!reserved.contains(s);
}
template<class T> std::optional<T> number(const std::string&s){T x{};auto [end,ec]=std::from_chars(s.data(),s.data()+s.size(),x);if(ec!=std::errc{}||end!=s.data()+s.size())return {};return x;}
Type type(const std::string&s){if(s=="i64")return Type::I64;if(s=="bool")return Type::Bool;if(s=="text")return Type::Text;throw std::runtime_error("unknown type "+s);}
TypedValue fallback(Type t){if(t==Type::I64)return TypedValue{int64_t{0}};if(t==Type::Bool)return TypedValue{false};return TypedValue{std::string{}};}
std::optional<Value> literal(const std::string&s){
 if(s=="true"||s=="false")return Value{Type::Bool,TypedValue{s=="true"},{}};
 if(s.starts_with("s:")){need(s.size()>2&&s.size()<=256,"invalid text");for(unsigned char c:s.substr(2))need(std::isalnum(c)||c=='_'||c=='-'||c=='.'||c==':'||c=='/',"invalid text character");return Value{Type::Text,TypedValue{s.substr(2)}, {}};}
 if(auto i=number<int64_t>(s))return Value{Type::I64,TypedValue{*i},{}};
 return {};
}
Type value_type(const TypedValue&v){if(std::holds_alternative<int64_t>(v.data))return Type::I64;if(std::holds_alternative<bool>(v.data))return Type::Bool;if(std::holds_alternative<std::string>(v.data))return Type::Text;throw std::runtime_error("unsupported native type");}
std::string read(const std::string&path,size_t limit=65536){std::ifstream f(path,std::ios::binary);need(bool(f),"cannot open supplied input");std::string s;char b[4096];while(f){f.read(b,sizeof(b));s.append(b,(size_t)f.gcount());need(s.size()<=limit,"input too large");}need(f.eof(),"input read failed");return s;}
Rows lex(const std::string&source,size_t max){
 std::istringstream f(source);std::string line;Rows rows;size_t n=0;
 while(std::getline(f,line)){++n;for(unsigned char c:line)need(c=='\t'||c=='\r'||(c>=32&&c<127),"non-ASCII or control byte");auto p=line.find('#');if(p!=std::string::npos)line.resize(p);std::istringstream ss(line);std::string t;Ins ins{{},n};while(ss>>t){need(t.size()<=256,"token too large");ins.t.push_back(t);}if(!ins.t.empty())rows.push_back(std::move(ins));need(rows.size()<=max,"too many records");}
 return rows;
}
Type operand_type(const std::string&s,const std::map<std::string,Type>&env){if(auto l=literal(s))return l->type;auto it=env.find(s);need(it!=env.end(),"unknown value "+s);return it->second;}
bool checkpoint_op(const std::string& op) {
    return op=="watch" || op=="retain" || op=="rollback";
}

// The guard must dominate every visible result, including diagnostic emits.
void check_guard(const Rows& rows) {
    if(rows.empty() || !checkpoint_op(rows.front().t.front())) return;
    std::set<std::string> guarded{rows.front().t[1]};
    for(const auto& line:rows) {
        const auto& t=line.t;
        auto depends=[&](size_t first){
            for(auto i=first;i<t.size();++i) if(guarded.contains(t[i])) return true;
            return false;
        };
        if(t[0]=="verify" && depends(7)) guarded.insert(t[1]);
        if(t[0]=="emit") need(guarded.contains(t[1]),"unguarded emit");
        if(t[0]=="yield") need(depends(3),"unguarded yield");
    }
}

Rows compile(const std::string&s){
 auto rows=lex(s,257);need(!rows.empty()&&rows[0].t==std::vector<std::string>{"ptah","1"},"expected ptah 1");rows.erase(rows.begin());
 std::map<std::string,Type> env;std::set<std::string> ids,claims,emits;std::set<Key> keys;
 for(const auto& in:rows){const auto&t=in.t;try{
  if(checkpoint_op(t[0])){
      need(&in==&rows.front() && t.size()==2 && symbol(t[1]),"expected one leading watch NAME, retain NAME or rollback NAME");
      ids.insert(t[1]);
      claims.insert(t[1]);
  }
  else if(t[0]=="observe"){need(t.size()==7&&symbol(t[1]),"observe NAME TYPE SUBJECT SCOPE SOURCE FIELD");need(ids.insert(t[1]).second,"duplicate symbol");for(size_t i=3;i<7;i++)need(name(t[i]),"bad source identifier");need(keys.insert({t[3],t[4],t[5]}).second,"one observed field per key in v0");env[t[1]]=type(t[2]);}
  else if(t[0]=="let"){need(t.size()==6&&symbol(t[1])&&t[2]=="=","let NAME = VALUE OP VALUE");need(ids.insert(t[1]).second,"duplicate symbol");need(operand_type(t[3],env)==Type::I64&&operand_type(t[5],env)==Type::I64,"integer arithmetic only");need(t[4]=="+"||t[4]=="-"||t[4]=="*"||t[4]=="/","invalid arithmetic operator");env[t[1]]=Type::I64;}
  else if(t[0]=="verify"){need(t.size()>=6&&symbol(t[1])&&t[2]=="=","verify NAME = VALUE CMP VALUE [after CLAIM ...]");need(ids.insert(t[1]).second,"duplicate symbol");auto a=operand_type(t[3],env),b=operand_type(t[5],env);need(a==b,"comparison type mismatch");need(t[4]=="=="||t[4]=="!="||(a==Type::I64&&(t[4]=="<"||t[4]=="<="||t[4]==">"||t[4]==">=")),"invalid comparison");if(t.size()>6){need(t.size()>=8&&t[6]=="after","after requires prior claims");std::set<std::string> deps;for(size_t i=7;i<t.size();i++)need(claims.contains(t[i])&&deps.insert(t[i]).second,"unknown/forward/duplicate dependency");}claims.insert(t[1]);}
  else if(t[0]=="emit"){need(t.size()==2&&claims.contains(t[1])&&emits.insert(t[1]).second,"emit prior unique claim");}
  else if(t[0]=="yield"){need(t.size()>=4&&env.contains(t[1])&&t[2]=="after","yield VALUE after CLAIM ...");need(emits.insert("__yield."+t[1]).second,"duplicate yield");std::set<std::string> ds;for(size_t i=3;i<t.size();i++)need(claims.contains(t[i])&&ds.insert(t[i]).second,"unknown/forward/duplicate yield dependency");}
  else throw std::runtime_error("unknown instruction "+t[0]);
 }catch(const std::exception&e){throw std::runtime_error("line "+std::to_string(in.line)+": "+e.what());}}
 need(!emits.empty(),"no emit");check_guard(rows);return rows;
}
uint64_t positive_epoch(const std::string& token) {
    auto n=number<uint64_t>(token);
    need(n && *n && std::to_string(*n)==token,"invalid checkpoint epoch");
    return *n;
}

bool registry_id(const std::string& s) {
    return s.size()==64 && s.find_first_not_of("0123456789abcdef")==std::string::npos;
}

Checkpoint load_checkpoint(const std::string& path) {
    auto rows=lex(read(path,4*1024*1024),8193);
    need(!rows.empty(),"empty checkpoint");
    const auto& h=rows.front().t;
    need(h.size()==4 && h[0]=="checkpoint" && h[1]=="1" && registry_id(h[3]),"bad checkpoint header");
    Checkpoint cp{positive_epoch(h[2]),h[3],{}};
    for(size_t i=1;i<rows.size();++i) {
        const auto& t=rows[i].t;
        need(t.size()==4 && t[0]=="record" && name(t[1]),"expected record ID TYPE LITERAL");
        auto v=literal(t[3]);
        need(v && type(t[2])==v->type,"checkpoint type mismatch");
        if(v->type==Type::I64)
            need(std::to_string(std::get<int64_t>(v->v->data))==t[3],"noncanonical checkpoint integer");
        cp.records.emplace_back(t[1],t[2]+" "+t[3]);
    }
    return cp;
}

// Five trailing host arguments. A caller that requires a guard cannot
// accidentally downgrade to an unguarded program or the other operation.
Finding check_pair(const std::string& op, char** args) {
    need(std::string(args[0])=="--"+op,"checkpoint operation mismatch");
    auto base=load_checkpoint(args[1]);
    auto replay=load_checkpoint(args[2]);
    auto current=positive_epoch(args[3]);
    if(op=="rollback") return check_rollback(base,replay,positive_epoch(args[4]),current);
    std::string target=args[4];
    if(op=="watch") {
        need(target=="same","watch requires the pinned registry");
        return check_watch(base,replay,current);
    }
    if(target=="same") return check_retention(base,replay,current);
    need(registry_id(target),"expected same or independent target registry digest");
    return check_retention(base,replay,current,target);
}

struct Snapshot {Heads heads;std::vector<Observation> obs;std::string digest;std::string checkpoint;};
Snapshot parse_snapshot(const std::string&s){
 Snapshot z;z.digest=Sha256::hash_hex(s);auto rows=lex(s,1024);
 for(auto&in:rows){const auto&t=in.t;
 if(t[0]=="head"){need(t.size()==5,"head SUBJECT SCOPE SOURCE REV");for(size_t i=1;i<4;i++)need(name(t[i]),"bad head identifier");auto r=number<uint64_t>(t[4]);need(r.has_value()&&std::to_string(*r)==t[4],"invalid head revision");need(z.heads.emplace(Key{t[1],t[2],t[3]},Head{*r}).second,"duplicate head");}
 else if(t[0]=="obs"){need(t.size()==10,"obs SUBJECT SCOPE SOURCE FIELD REV KIND STATE TYPE VALUE");for(size_t i=1;i<5;i++)need(name(t[i]),"bad observation identifier");auto r=number<uint64_t>(t[5]);need(r&&*r>0&&std::to_string(*r)==t[5],"invalid observation revision");
  Observation o;o.subject_id=t[1];o.permission_scope=t[2];o.provenance.source=t[3];o.provenance.revision=t[5];o.uncertainty.abstained=false;
  if(t[6]=="direct")o.evidence_kind=EvidenceKind::DIRECT_OBSERVATION;else if(t[6]=="effect")o.evidence_kind=EvidenceKind::VERIFIED_EFFECT;else if(t[6]=="predicted")o.evidence_kind=EvidenceKind::PREDICTION;else if(t[6]=="remembered")o.evidence_kind=EvidenceKind::REMEMBERED;else throw std::runtime_error("invalid evidence kind");
  need(t[7]=="settled"||t[7]=="pending"||t[7]=="failed","invalid settlement");o.settlement_state=t[7];
  auto v=literal(t[9]);need(v&&v->type==type(t[8]),"invalid typed snapshot value");o.fields[t[4]]=*v->v;
  std::string canonical;for(auto&x:t)canonical+=std::to_string(x.size())+"#"+x;o.provenance.content_sha256=Sha256::hash_hex(canonical);z.obs.push_back(std::move(o));
 }else throw std::runtime_error("unknown snapshot record");
 }return z;
}

struct Obligation{std::string label;Key key;std::string field;TypedValue expected;std::string op;};
struct Derivation{Key key;std::string field;Type type;std::string op;std::optional<Value> rhs;};
struct Equality {
    std::string label;
    Type type;
    Key left;
    std::string left_field;
    Key right;
    std::string right_field;
};
struct OutputContract {
    Type type;
    std::vector<Obligation> requirements;
    std::optional<Derivation> derivation;
    std::vector<Equality> equalities;
    std::set<std::string> labels;
};
void reserve_label(OutputContract& out,const std::string& label) {
    need(symbol(label) && label!="source" && label!="relation","invalid contract label");
    need(out.labels.insert(label).second,"duplicate contract requirement");
}
struct Contract{std::map<std::string,OutputContract> outputs;std::string digest;std::optional<Coverage> coverage; std::set<std::string> authorities; Versions dependencies;};
Contract parse_contract(const std::string& text,const Rows& program){
 Contract c{{},Sha256::hash_hex(text),std::nullopt,{}, {}};auto rows=lex(text,1600);
 need(!rows.empty(),"missing contract");
 bool multi=rows.front().t==std::vector<std::string>{"contract","3"};
 if(multi || rows.front().t==std::vector<std::string>{"contract","2"}){
    rows.erase(rows.begin());
    need(!rows.empty() && rows.front().t.size()==2 && rows.front().t[0]=="coverage","expected coverage EPOCH");
    const auto& token=rows.front().t[1];
    auto epoch=number<uint64_t>(token);
    need(epoch && *epoch && std::to_string(*epoch)==token,"invalid coverage epoch");
    c.coverage=Coverage{*epoch,{}};
    rows.erase(rows.begin());
    if(multi){
        while(!rows.empty() && rows.front().t[0]=="authority"){
            auto& a=rows.front().t;
            need(a.size()==2 && name(a[1]) && c.authorities.insert(a[1]).second,"invalid authority");
            rows.erase(rows.begin());
        }
        need(c.authorities.size()>=2 && c.authorities.size()<=32,"expected 2..32 authorities");
        while(!rows.empty() && rows.front().t[0]=="dependency"){
            auto& d=rows.front().t;
            need(d.size()==3 && name(d[1]),"invalid dependency");
            auto v=number<uint64_t>(d[2]);
            need(v && *v && std::to_string(*v)==d[2] && c.dependencies.emplace(d[1],*v).second,"invalid version");
            rows.erase(rows.begin());
        }
        need(!c.dependencies.empty() && c.dependencies.size()<=256,"dependency inventory required");
    }
    while(!rows.empty() && rows.front().t[0]=="member"){
        const auto& m=rows.front().t;
        need(m.size()==3 && name(m[1]) && m[2].size()==64 &&
             m[2].find_first_not_of("0123456789abcdef")==std::string::npos,"invalid member");
        need(c.coverage->members.emplace(m[1],m[2]).second,"duplicate member");
        rows.erase(rows.begin());
    }
    need(!c.coverage->members.empty() && c.coverage->members.size()<=1024,"invalid inventory size");
 }else{
    need(rows[0].t==std::vector<std::string>{"contract","1"},"expected contract 1, 2 or 3");
    rows.erase(rows.begin());
 }
 need(rows.size()<=256,"too many contract clauses");
 for(auto&in:rows){auto&t=in.t;
 if(t[0]=="output"){need(t.size()==3&&symbol(t[1]),"output NAME TYPE");need(c.outputs.emplace(t[1],OutputContract{type(t[2]),{}, {},{}, {}}).second,"duplicate contract output");}
 else if(t[0]=="require_equal"){
    need(multi && t.size()==12 && c.outputs.contains(t[1]),
         "contract 3: require_equal OUTPUT LABEL TYPE SUBJECT SCOPE SOURCE FIELD SUBJECT SCOPE SOURCE FIELD");
    auto& out=c.outputs.at(t[1]);
    reserve_label(out,t[2]);
    for(size_t i=4;i<12;++i) need(name(t[i]),"bad equality source identifier");
    Key left{t[4],t[5],t[6]},right{t[8],t[9],t[10]};
    need(left!=right,"equality requires distinct keys");
    out.equalities.push_back({t[2],type(t[3]),left,t[7],right,t[11]});
 }
 else if(t[0]=="require"){
  need((t.size()==9||t.size()==10)&&c.outputs.contains(t[1])&&symbol(t[2]),"require OUTPUT LABEL TYPE SUBJECT SCOPE SOURCE FIELD [CMP] VALUE");
  auto&out=c.outputs.at(t[1]);reserve_label(out,t[2]);
  for(size_t i=4;i<8;i++)need(name(t[i]),"bad requirement source identifier");
  auto op=t.size()==9?std::string("=="):t[8];auto v=literal(t.back());need(v&&v->type==type(t[3]),"bad requirement typed value");need(op=="=="||op=="!="||(v->type==Type::I64&&(op=="<"||op=="<="||op==">"||op==">=")),"bad requirement comparison");
  out.requirements.push_back({t[2],{t[4],t[5],t[6]},t[7],*v->v,op});
 }else if(t[0]=="derive"){
  need((t.size()==8||t.size()==9)&&c.outputs.contains(t[1]),"derive OUTPUT TYPE SUBJECT SCOPE SOURCE FIELD copy | OP VALUE");
  auto&out=c.outputs.at(t[1]);auto ty=type(t[2]);need(!out.derivation&&ty==out.type,"duplicate/type mismatch derivation");
  for(size_t i=3;i<7;i++)need(name(t[i]),"bad derivation source identifier");
  std::optional<Value> rhs;
  if(t[7]=="copy")need(t.size()==8,"copy takes no operand");
  else{need(t.size()==9&&ty==Type::I64&&(t[7]=="+"||t[7]=="-"||t[7]=="*"||t[7]=="/"),"checked i64 literal derivation only");rhs=literal(t[8]);need(rhs&&rhs->type==Type::I64,"invalid derivation literal");}
  out.derivation=Derivation{{t[3],t[4],t[5]},t[6],ty,t[7],rhs};
 }else throw std::runtime_error("unknown contract record");
 }
 std::set<std::string> seen;for(auto&i:program)if(i.t[0]=="yield")seen.insert(i.t[1]);
 need(!seen.empty()&&seen.size()==c.outputs.size(),"contract must cover each yield exactly");
 for(auto&name:seen)need(c.outputs.contains(name)&&c.outputs.at(name).derivation.has_value(),"missing output derivation");
 return c;
}
std::optional<TypedValue> current_value(const Snapshot& z,const Key&k,const std::string&field,Type ty){
 auto hi=z.heads.find(k);
 if(hi!=z.heads.end()&&hi->second.revision>0)
 for(const auto&o:z.obs)if(o.subject_id==k.subject&&o.permission_scope==k.scope&&o.provenance.source==k.source&&o.provenance.revision==std::to_string(hi->second.revision)&&(o.evidence_kind==EvidenceKind::DIRECT_OBSERVATION||o.evidence_kind==EvidenceKind::VERIFIED_EFFECT)&&o.settlement_state=="settled"){
  auto fi=o.fields.find(field);if(fi!=o.fields.end()&&value_type(fi->second)==ty)return fi->second;
 }
 return {};
}
Value get(const std::string&s,const std::map<std::string,Value>&env){if(auto v=literal(s))return *v;return env.at(s);}
std::set<std::string> deps(const Value&a,const Value&b){auto d=a.deps;d.insert(b.deps.begin(),b.deps.end());return d;}
Value calc(const Value&a,const Value&b,const std::string&op){
 Value c{Type::I64,{},deps(a,b)};if(!a.v||!b.v)return c;
 auto x=std::get<int64_t>(a.v->data),y=std::get<int64_t>(b.v->data);int64_t r{};bool overflow=false;
 if(op=="+")overflow=__builtin_add_overflow(x,y,&r);else if(op=="-")overflow=__builtin_sub_overflow(x,y,&r);else if(op=="*")overflow=__builtin_mul_overflow(x,y,&r);else {if(y==0||(x==std::numeric_limits<int64_t>::min()&&y==-1))return c;r=x/y;}
 if(!overflow)c.v=TypedValue{r};
 return c;
}
std::optional<bool> cmp(const Value&a,const Value&b,const std::string&op){
 if(!a.v||!b.v)return {};
 if(op=="==")return *a.v==*b.v;
 if(op=="!=")return !(*a.v==*b.v);
 auto x=std::get<int64_t>(a.v->data),y=std::get<int64_t>(b.v->data);
 if(op=="<")return x<y;
 if(op=="<=")return x<=y;
 if(op==">")return x>y;
 return x>=y;
}
std::string label(Verdict v){if(v==Verdict::verified)return "verified";if(v==Verdict::refuted)return "refuted";return "deferred";}
int execute(const Rows&rows,const std::string&program,Snapshot z,const std::optional<Contract>& contract, std::ostream& output=std::cout){
 std::map<std::string,Value> env;std::map<std::string,Value> yields;std::vector<Claim> claims;std::vector<std::string> emits;auto ph=Sha256::hash_hex(program);
 for(auto&in:rows){auto&t=in.t;
 if(checkpoint_op(t[0])){
    need(!z.checkpoint.empty(),"missing verified checkpoint");
    Key k{t[1],"compute","__ptah_checkpoint"};
    z.heads.emplace(k,Head{1});
    claims.push_back({t[1],k,"value",TypedValue{true},{}});
    Observation o;
    o.subject_id=k.subject;
    o.permission_scope=k.scope;
    o.provenance.source=k.source;
    o.provenance.revision="1";
    o.provenance.content_sha256=Sha256::hash_hex("ptah/checkpoint-claim/v1/"+ph+z.checkpoint);
    o.uncertainty.abstained=false;
    o.fields["value"]=TypedValue{true};
    z.obs.push_back(std::move(o));
 }else if(t[0]=="observe"){
  Key k{t[3],t[4],t[5]};auto ty=type(t[2]);std::string id="__obs."+t[1];Value v{ty,{}, {id}};
  v.v=current_value(z,k,t[6],ty);
  claims.push_back({id,k,t[6],v.v.value_or(fallback(ty)),{}});env.emplace(t[1],std::move(v));
 }else if(t[0]=="let"){env.emplace(t[1],calc(get(t[3],env),get(t[5],env),t[4]));}
 else if(t[0]=="verify"){
  auto a=get(t[3],env),b=get(t[5],env);auto ds=deps(a,b);for(size_t j=7;j<t.size();j++)ds.insert(t[j]);
  Key k{"__calc."+t[1],"compute","__ptah_eval"};z.heads.emplace(k,Head{1});
  claims.push_back({t[1],k,"value",TypedValue{true},std::vector<std::string>(ds.begin(),ds.end())});
  if(auto result=cmp(a,b,t[4])){Observation o;o.subject_id=k.subject;o.permission_scope=k.scope;o.provenance.source=k.source;o.provenance.revision="1";o.uncertainty.abstained=false;o.fields["value"]=TypedValue{*result};o.provenance.content_sha256=Sha256::hash_hex(ph+"#"+t[1]+"#"+(*result?"1":"0"));z.obs.push_back(std::move(o));}
 }else if(t[0]=="yield"){
  auto v=env.at(t[1]);auto ds=v.deps;for(size_t j=3;j<t.size();j++)ds.insert(t[j]);
  auto id="__yield."+t[1];
  if(contract){
   const auto&out=contract->outputs.at(t[1]);need(out.type==v.type,"yield/contract type mismatch");
   auto prefix="__contract."+t[1]+".";
   for(const auto&r:out.requirements){
    auto rid=prefix+r.label;
    if(r.op=="==")claims.push_back({rid,r.key,r.field,r.expected,{}});
    else{
     auto oid=rid+".source";auto ty=value_type(r.expected);Value actual{ty,current_value(z,r.key,r.field,ty),{oid}},expect{ty,r.expected,{}};
     claims.push_back({oid,r.key,r.field,actual.v.value_or(fallback(ty)),{}});
     Key k{rid,"compute","__ptah_contract"};z.heads.emplace(k,Head{1});claims.push_back({rid,k,"value",TypedValue{true},{oid}});
     if(auto outcome=cmp(actual,expect,r.op)){Observation o;o.subject_id=k.subject;o.permission_scope=k.scope;o.provenance.source=k.source;o.provenance.revision="1";o.uncertainty.abstained=false;o.fields["value"]=TypedValue{*outcome};o.provenance.content_sha256=Sha256::hash_hex(contract->digest+"#"+z.digest+"#"+ph+"#"+rid+"#"+(*outcome?"1":"0"));z.obs.push_back(std::move(o));}
    }
    ds.insert(rid);
   }
   for(const auto& eq:out.equalities){
      // Native verification must settle the reference before comparing the candidate.
      // A fallback only preserves the required schema on a missing reference.
      auto expected=current_value(z,eq.right,eq.right_field,eq.type).value_or(fallback(eq.type));
      // Colon cannot occur in an identifier, even if a label includes dots.
      auto eid="__equal:"+t[1]+":"+eq.label;
      auto ref=eid+":reference";
      claims.push_back({ref,eq.right,eq.right_field,expected,{}});
      claims.push_back({eid,eq.left,eq.left_field,expected,{ref}});
      ds.insert(eid);
   }
   const auto&d=*out.derivation;auto sid=prefix+"source",rid=prefix+"relation";
   Value observed{d.type,current_value(z,d.key,d.field,d.type),{sid}};
   claims.push_back({sid,d.key,d.field,observed.v.value_or(fallback(d.type)),{}});
   Value desired=d.op=="copy"?observed:calc(observed,*d.rhs,d.op);
   Key relation{rid,"compute","__ptah_contract"};z.heads.emplace(relation,Head{1});
   claims.push_back({rid,relation,"value",desired.v.value_or(fallback(d.type)),{sid}});
   if(v.v&&desired.v){Observation o;o.subject_id=relation.subject;o.permission_scope=relation.scope;o.provenance.source=relation.source;o.provenance.revision="1";o.uncertainty.abstained=false;o.fields["value"]=*v.v;o.provenance.content_sha256=Sha256::hash_hex(contract->digest+"#"+z.digest+"#"+ph+"#"+rid);z.obs.push_back(std::move(o));}
   ds.insert(rid);
  }
  Key k{id,"compute","__ptah_eval"};z.heads.emplace(k,Head{1});
  claims.push_back({id,k,"value",v.v.value_or(fallback(v.type)),std::vector<std::string>(ds.begin(),ds.end())});
  if(v.v){Observation o;o.subject_id=k.subject;o.permission_scope=k.scope;o.provenance.source=k.source;o.provenance.revision="1";o.uncertainty.abstained=false;o.fields["value"]=*v.v;o.provenance.content_sha256=Sha256::hash_hex(ph+"#"+(contract?contract->digest+"#"+z.digest:std::string{})+"#"+id);z.obs.push_back(std::move(o));}
  yields.emplace(id,v);emits.push_back(id);
 }else emits.push_back(t[1]);
 }
 auto r=verify(claims,z.heads,z.obs);bool ok=true;bool atomic_pass=true;if(contract)for(const auto&[id,v]:yields){(void)v;if(r.at(id).verdict!=Verdict::verified)atomic_pass=false;}
 for(auto&id:emits){
  auto&f=r.at(id);auto yi=yields.find(id);const bool withheld=contract&&yi!=yields.end()&&!atomic_pass&&f.verdict==Verdict::verified;ok=ok&&!withheld&&f.verdict==Verdict::verified;
  output<<"{\"claim\":\""<<(yi==yields.end()?id:id.substr(8))<<"\",\"verdict\":\""<<(withheld?"deferred":label(f.verdict))<<"\",\"reason\":\""<<(withheld?"contract_atomic_release":f.reason)<<"\",\"receipt\":\""<<(withheld?"":f.receipt)<<"\",\"program_sha256\":\""<<ph<<"\"";
  if(yi!=yields.end()){
   auto&v=yi->second;output<<",\"type\":\""<<(v.type==Type::I64?"i64":v.type==Type::Bool?"bool":"text")<<"\",\"value\":";
   if(withheld||f.verdict!=Verdict::verified||!v.v)output<<"null";
   else if(v.type==Type::I64)output<<std::get<int64_t>(v.v->data);
   else if(v.type==Type::Bool)output<<(std::get<bool>(v.v->data)?"true":"false");
   else output<<"\""<<std::get<std::string>(v.v->data)<<"\"";
  }
  if(contract&&yi!=yields.end()){
   output<<",\"contract_sha256\":\""<<contract->digest<<"\",\"snapshot_sha256\":\""<<z.digest<<"\",\"blockers\":[";
   std::map<std::string,const Claim*> byid;for(const auto&cl:claims)byid.emplace(cl.id,&cl);
   std::vector<std::string> stack{id};if(withheld)for(const auto&[other,value]:yields){(void)value;if(r.at(other).verdict!=Verdict::verified)stack.push_back(other);}std::set<std::string> visited;bool first=true;
   while(!stack.empty()){
    auto cid=stack.back();stack.pop_back();if(!visited.insert(cid).second)continue;const auto&finding=r.at(cid);auto cl=byid.at(cid);
    if(finding.verdict==Verdict::verified)continue;
    if(finding.reason=="unverified_dependency"){
     for(auto dep:cl->requires_verified)stack.push_back(dep);
    }else{
     if(!first)output<<",";
     first=false;
     output<<"{\"id\":\""<<cid<<"\",\"verdict\":\""<<label(finding.verdict)<<"\",\"reason\":\""<<finding.reason<<"\",\"subject\":\""<<cl->key.subject<<"\",\"scope\":\""<<cl->key.scope<<"\",\"source\":\""<<cl->key.source<<"\",\"field\":\""<<cl->field<<"\"}";
    }
   }
   output<<"]";
  }
  output<<"}\n";
 }
 return ok?0:2;
}
Inventory load_view(const std::string& dir,const std::string& id){
    auto rows=lex(read((dir+"/"+id+".inventory").c_str()),1281);
    need(!rows.empty(),"missing inventory");
    const auto& h=rows[0].t;
    if(rows.size()==1 && h==std::vector<std::string>{"unavailable",id}) return Inventory{id,{},{}};
    need(h.size()==3 && h[0]=="inventory" && h[1]==id,"wrong inventory identity");
    Inventory v{id,{},{}};
    for(size_t i=0;i<rows.size();++i){
        const auto& t=rows[i].t;
        need(t.size()==3 && name(t[1]),"invalid inventory row");
        if(t[0]=="member"){
            need(v.records.members.emplace(t[1],t[2]).second,"duplicate member");
        }else{
            auto n=number<uint64_t>(t[2]);
            need(n && *n && std::to_string(*n)==t[2],"invalid inventory revision");
            if(!i) v.records.epoch=*n;
            else need(t[0]=="dependency" && v.dependencies.emplace(t[1],*n).second,"invalid dependency");
        }
    }
    return v;
}
int main(int argc,char**argv){try{
 if(argc==2 && std::string(argv[1])=="--capabilities"){
    std::cout<<R"({"checkpoint_instructions":["retain","rollback","watch"],"checkpoint_format":1,"contracts":[1,2,3],"contract3_clauses":["require","require_equal","derive"],"strict":"--run PROGRAM SNAPSHOT --contract POLICY --inventories DIR --workers N","worker_range":[1,32],"automatic":"auto or auto:CAP","policy":"authority ID (2..32), dependency ID VERSION, member ID SHA256","refresh":["dependency_changed","stale_inventory","incomplete_inventory"],"deferred":"withhold and refresh evidence","invalid":"check input or host configuration"})"<<"\n";
    return 0;
 }
 need(argc>=3,"usage: ptah --check FILE | --run FILE SNAPSHOT");std::string cmd=argv[1];auto source=read(argv[2]);auto rows=compile(source);
 if(cmd=="--check"&&argc==3){std::cout<<"compiled "<<rows.size()<<" instructions\n";return 0;}
 std::optional<Finding> guard;
 if(checkpoint_op(rows.front().t[0])){
    need(cmd=="--run" && (argc==9||argc==11||argc==13||argc==15),"missing checkpoint host arguments");
    argc-=5;
    guard=check_pair(rows.front().t[0],argv+argc);
 }
 need(cmd=="--run"&&(argc==4||argc==6||argc==8||argc==10),"usage: ptah --check FILE | --run FILE SNAPSHOT [--contract HOST_CONTRACT [--epoch CURRENT]]");
 std::optional<Contract> contract;if(argc>=6){need(std::string(argv[4])=="--contract","expected --contract");contract=parse_contract(read(argv[5]),rows);}
 if(guard && contract && contract->coverage)
    need(contract->coverage->epoch==positive_epoch(argv[argc+3]),"checkpoint and contract epochs differ");
 if(guard && guard->verdict!=Verdict::verified){
    std::cout<<"{\"claim\":\""<<rows.front().t[1]<<"\",\"verdict\":\""<<label(guard->verdict)
             <<"\",\"reason\":\""<<guard->reason<<"\",\"receipt\":\"\",\"value\":null}\n";
    return 2;
 }
 auto inputs=[&](const std::string& payload){
    auto z=parse_snapshot(payload);
    if(guard) z.checkpoint=guard->receipt;
    return z;
 };
 auto snapshot=read(argv[3]);
 if(contract && contract->coverage){
    bool multi=!contract->authorities.empty();
    unsigned workers=1,cap=0;
    uint64_t epoch=0;
    if(multi){
        need(argc==10 && std::string(argv[6])=="--inventories" && std::string(argv[8])=="--workers","contract 3 needs --inventories DIR --workers N");
        std::string mode=argv[9];
        if(mode=="auto") cap=parallel::max_workers;
        else if(mode.starts_with("auto:")){
            cap=number<unsigned>(mode.substr(5)).value_or(0);
            need(cap && cap<=parallel::max_workers,"invalid worker cap");
        }else workers=number<unsigned>(mode).value_or(0);
        need(workers && workers<=parallel::max_workers,"invalid worker count");
    }else{
        need(argc==8 && std::string(argv[6])=="--epoch","strict contract requires host epoch");
        epoch=number<uint64_t>(argv[7]).value_or(0);
        need(std::to_string(epoch)==argv[7],"invalid host epoch");
    }
    Records records;
    std::string payload;
    for(const auto& row:lex(snapshot,1024)){
        const auto& t=row.t;
        need(t.size()>=3 && t[0]=="record" && name(t[1]),"expected record ID head|obs ...");
        std::string canonical;
        for(size_t i=2;i<t.size();++i){
            if(i>2) canonical+=' ';
            canonical+=t[i];
        }
        records.emplace_back(t[1],canonical);
        payload+=canonical+"\n";
    }
    if(multi){
        if(cap) workers=inventory_workers(records,cap);
        const InventoryPolicy policy{contract->authorities,*contract->coverage,contract->dependencies};
        auto reload=[&]{
            std::vector<Inventory> views;
            for(const auto& id:policy.authorities) views.push_back(load_view(argv[7],id));
            return views;
        };
        std::ostringstream buffer;
        int status=2;
        auto gate=checked_evaluation(policy,records,workers,reload,[&](const std::string& receipt){
            auto z=inputs(payload);
            z.digest=Sha256::hash_hex("ptah-16/covered/"+receipt+z.digest);
            status=execute(rows,source,std::move(z),contract,buffer);
            return Finding{Verdict::verified,"checked_buffer",receipt};
        });
        if(gate.verdict!=Verdict::verified){
            std::cout<<"{\"verdict\":\"deferred\",\"reason\":\""<<gate.reason
                     <<"\",\"receipt\":\"\",\"value\":null}\n";
            return 2;
        }
        std::cout<<buffer.str();
        return status;
    }
    const auto coverage=check_coverage(*contract->coverage,epoch,hash_records(records,1));
    if(coverage.verdict!=Verdict::verified){
        std::cout<<"{\"verdict\":\"deferred\",\"reason\":\""<<coverage.reason
                 <<"\",\"receipt\":\"\",\"value\":null}\n";
        return 2;
    }
    auto z=inputs(payload);
    z.digest=Sha256::hash_hex("ptah-15/covered/"+coverage.receipt+z.digest);
    return execute(rows,source,std::move(z),contract);
 }
 need(argc<=6,"strict options require contract 2 or 3");
 return execute(rows,source,inputs(snapshot),contract);
 }catch(const std::exception&e){std::cerr<<e.what()<<"\n";return 1;}}
