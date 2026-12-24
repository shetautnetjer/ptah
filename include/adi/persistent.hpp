#pragma once
#include "adi/workspace.hpp"
#include <sqlite3.h>
#include <algorithm>
#include <optional>
namespace adi::ptah {
// Trusted host database, one connection per worker. Index UTF-8 text lines.
class PersistentIndex {
    sqlite3* db=nullptr;
    void sql(const char* s) {
        if(sqlite3_exec(db,s,nullptr,nullptr,nullptr)!=SQLITE_OK)
            throw std::runtime_error(sqlite3_errmsg(db));
    }
    struct Statement {
        sqlite3_stmt* stmt=nullptr;
        Statement(sqlite3* db,const char* s) {
            if(sqlite3_prepare_v2(db,s,-1,&stmt,nullptr)!=SQLITE_OK)
                throw std::runtime_error(sqlite3_errmsg(db));
        }
        Statement(const Statement&)=delete;
        ~Statement(){sqlite3_finalize(stmt);}
        void bind(int i,const std::string& s){
            if(s.find('\0')!=std::string::npos || sqlite3_bind_text64(stmt,i,s.c_str(),s.size(),SQLITE_TRANSIENT,SQLITE_UTF8)!=SQLITE_OK)
                throw std::invalid_argument("invalid text");
        }
        bool row(){
            int rc=sqlite3_step(stmt);
            if(rc==SQLITE_ROW)return true;
            if(rc!=SQLITE_DONE)throw std::runtime_error(sqlite3_errmsg(sqlite3_db_handle(stmt)));
            return false;
        }
        std::string field(int i){
            auto p=sqlite3_column_text(stmt,i);
            if(!p)throw std::runtime_error("missing field");
            return reinterpret_cast<const char*>(p);
        }
    };
    // One worker owns the connection. Reuse the query plans only. A lease
    // releases the cursor and all arguments, including on a failed bind.
    std::optional<Statement> read_head,search_fts,search_literal;
    struct Lease {
        Statement& query;
        Lease(std::optional<Statement>& slot,sqlite3* db,const char* text)
            : query(slot ? *slot : slot.emplace(db,text)) {}
        Lease(const Lease&)=delete;
        ~Lease(){
            sqlite3_reset(query.stmt);
            sqlite3_clear_bindings(query.stmt);
        }
    };
public:
    explicit PersistentIndex(const std::string& path){
        if(path.empty() || path.find('\0')!=std::string::npos)
            throw std::invalid_argument("invalid database path");
        try {
            if(sqlite3_open(path.c_str(),&db)!=SQLITE_OK)throw std::runtime_error("open failed");
            sqlite3_busy_timeout(db,3000);
            sql("CREATE TABLE IF NOT EXISTS pt_history(repo TEXT,tree TEXT,rev TEXT,PRIMARY KEY(repo,tree,rev));"
                "CREATE TABLE IF NOT EXISTS pt_heads(repo TEXT,tree TEXT,rev TEXT,PRIMARY KEY(repo,tree));"
                "CREATE VIRTUAL TABLE IF NOT EXISTS pt_lines USING fts5(repo UNINDEXED,tree UNINDEXED,path UNINDEXED,num UNINDEXED,body,tokenize='trigram case_sensitive 1')");
        } catch(...){sqlite3_close(db);throw;}
    }
    PersistentIndex(const PersistentIndex&)=delete;
    ~PersistentIndex(){
        read_head.reset();
        search_fts.reset();
        search_literal.reset();
        sqlite3_close(db);
    }
    // Explicit mixed-tree capture. Report exclusions to the host for coverage decisions.
    struct TextRefresh {
        bool published;
        std::vector<std::string> excluded;
    };
    [[nodiscard]] TextRefresh replace_text(const WorkspaceKey& k,const std::string& expected,
                                           const std::string& rev,Documents docs){
        std::vector<std::string> excluded;
        for(auto it=docs.begin();it!=docs.end();){
            if(it->second.bytes.find('\0')==std::string::npos){++it;continue;}
            excluded.push_back(it->first);
            it=docs.erase(it);
        }
        return {replace(k,expected,rev,docs),std::move(excluded)};
    }
    bool replace(const WorkspaceKey& k,const std::string& expected,const std::string& rev,const Documents& docs){
        if(k.repository.empty()||k.worktree.empty()||rev.empty()||rev==expected)throw std::invalid_argument("need fresh generation");
        sql("BEGIN IMMEDIATE");
        try {
            Statement head(db,"SELECT rev FROM pt_heads WHERE repo=? AND tree=?");
            head.bind(1,k.repository);head.bind(2,k.worktree);
            if((head.row()?head.field(0):"")!=expected){sql("ROLLBACK");return false;}
            sqlite3_reset(head.stmt);
            Statement reserve(db,"INSERT OR IGNORE INTO pt_history VALUES(?,?,?)");
            reserve.bind(1,k.repository);reserve.bind(2,k.worktree);reserve.bind(3,rev);reserve.row();
            if(sqlite3_changes(db)!=1){sql("ROLLBACK");return false;}
            Statement del(db,"DELETE FROM pt_lines WHERE repo=? AND tree=?");
            del.bind(1,k.repository);del.bind(2,k.worktree);del.row();
            Statement add(db,"INSERT INTO pt_lines VALUES(?,?,?,?,?)");
            for(const auto& [path,d]:docs){
                std::size_t start=0,line=0;
                while(start<d.bytes.size()){
                    auto end=d.bytes.find('\n',start);
                    add.bind(1,k.repository);add.bind(2,k.worktree);add.bind(3,path);
                    auto body=d.bytes.substr(start,end-start);
                    if(end!=std::string::npos && !body.empty() && body.back()=='\r')body.pop_back();
                    add.bind(4,std::to_string(++line));add.bind(5,body);
                    add.row();sqlite3_reset(add.stmt);
                    if(end==std::string::npos)break;
                    start=end+1;
                }
            }
            Statement put(db,"INSERT OR REPLACE INTO pt_heads VALUES(?,?,?)");
            put.bind(1,k.repository);put.bind(2,k.worktree);put.bind(3,rev);put.row();
            sql("COMMIT");return true;
        }catch(...){sqlite3_exec(db,"ROLLBACK",nullptr,nullptr,nullptr);throw;}
    }
    std::vector<Match> find(const WorkspaceKey& k,const std::string& rev,const std::string& q){
        if(q.empty()||q.find_first_of("\n")!=std::string::npos)throw std::invalid_argument("literal required");
        bool fast=q.size()>=3 && std::all_of(q.begin(),q.end(),[](unsigned char c){return c>=32&&c<127;});
        sql("BEGIN");
        try{
            Lease head(read_head,db,"SELECT rev FROM pt_heads WHERE repo=? AND tree=?");
            auto& h=head.query;
            h.bind(1,k.repository);h.bind(2,k.worktree);
            if(!h.row()||h.field(0)!=rev)throw std::runtime_error("stale generation");
            sqlite3_reset(h.stmt);
            Lease search(fast?search_fts:search_literal,db,fast?
                "SELECT path,num,body FROM pt_lines WHERE repo=? AND tree=? AND body MATCH ? ORDER BY path,CAST(num AS INTEGER)":
                "SELECT path,num,body FROM pt_lines WHERE repo=? AND tree=? AND instr(body,?) ORDER BY path,CAST(num AS INTEGER)");
            auto& s=search.query;
            std::string term;
            if(fast){term='"';for(char c:q){term+=c;if(c=='"')term+=c;}term+='"';}
            s.bind(1,k.repository);s.bind(2,k.worktree);s.bind(3,fast?term:q);
            std::vector<Match> out;
            while(s.row()){
                auto line=s.field(2);auto pos=line.find(q);
                if(pos!=std::string::npos)out.push_back({s.field(0),std::stoul(s.field(1)),pos+1,line});
            }
            sql("COMMIT");return out;
        }catch(...){sqlite3_exec(db,"ROLLBACK",nullptr,nullptr,nullptr);throw;}
    }
};
}
