// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "local_sqlite.h"
#include "story_brain_core.h"
namespace hearing {
class Store:public LocalSqlite {
    static int value(void*p,int n,char**v,char**){if(n==1&&v[0])*static_cast<std::string*>(p)=v[0];return 0;}
    bool get(const std::string&q,std::string&v){return query(q,value,&v);}
public:
    bool open(const std::string&p){return connect(p,"CREATE TABLE IF NOT EXISTS hearing_meta(book TEXT PRIMARY KEY, signature TEXT NOT NULL);CREATE TABLE IF NOT EXISTS hearing_chunks(book TEXT NOT NULL,idx INTEGER NOT NULL,body TEXT NOT NULL,dropped INTEGER NOT NULL,PRIMARY KEY(book,idx));CREATE TABLE IF NOT EXISTS hearing_brain_meta(book TEXT PRIMARY KEY, signature TEXT NOT NULL, enabled INTEGER NOT NULL);CREATE TABLE IF NOT EXISTS hearing_brain_verdict(book TEXT NOT NULL, ms INTEGER NOT NULL, place INTEGER NOT NULL, verdict INTEGER NOT NULL, PRIMARY KEY(book,ms,place));");}
    bool reset(const std::string&key){
        auto k=literal(key);if(!query("BEGIN IMMEDIATE"))return false;
        if(query("DELETE FROM hearing_brain_verdict WHERE book="+k+";DELETE FROM hearing_brain_meta WHERE book="+k+";DELETE FROM hearing_chunks WHERE book="+k+";DELETE FROM hearing_meta WHERE book="+k+";")&&query("COMMIT"))return true;
        query("ROLLBACK");return false;
    }
    bool prepare(const std::string&key,const std::string&sig,bool*changed=nullptr){
        auto k=literal(key);if(!query("BEGIN IMMEDIATE"))return false;
        std::string old;bool ok=get("SELECT signature FROM hearing_meta WHERE book="+k,old);
        if(ok&&old!=sig)ok=query("DELETE FROM hearing_brain_verdict WHERE book="+k+";DELETE FROM hearing_brain_meta WHERE book="+k+";DELETE FROM hearing_chunks WHERE book="+k+";DELETE FROM hearing_meta WHERE book="+k+";INSERT INTO hearing_meta VALUES("+k+","+literal(sig)+");");
        if(ok&&query("COMMIT")){if(changed)*changed=old!=sig;return true;}query("ROLLBACK");return false;
    }
    bool prepare_brain(const std::string&key,const std::string&sig,bool enabled){
        auto k=literal(key);if(!query("BEGIN IMMEDIATE"))return false;
        std::string old;bool ok=get("SELECT signature FROM hearing_brain_meta WHERE book="+k,old);
        if(ok&&enabled&&old!=sig)ok=query("DELETE FROM hearing_brain_verdict WHERE book="+k+";DELETE FROM hearing_brain_meta WHERE book="+k+";INSERT INTO hearing_brain_meta VALUES("+k+","+literal(sig)+",1);");
        else if(ok)ok=query("UPDATE hearing_brain_meta SET enabled="+std::to_string(int(enabled))+" WHERE book="+k);
        if(ok&&query("COMMIT"))return true;query("ROLLBACK");return false;
    }
    bool brain_enabled(const std::string&key,bool&enabled){
        std::string s;if(!get("SELECT enabled FROM hearing_brain_meta WHERE book="+literal(key),s))return false;
        enabled=s=="1";return s.empty()||s=="0"||s=="1";
    }
    // Return OFF for a missing verdict. No text or model path is persisted.
    bool brain_get(const std::string&key,const StoryProposal&p,int&v){
        std::string s;if(!get("SELECT verdict FROM hearing_brain_verdict WHERE book="+literal(key)+" AND ms="+std::to_string(p.ms)+" AND place="+std::to_string(p.place),s))return false;
        v=s=="1"?ST_BRAIN_PRESENT:s=="2"?ST_BRAIN_MENTIONED:s=="3"?ST_BRAIN_UNSURE:ST_BRAIN_OFF;
        return s.empty()||v!=ST_BRAIN_OFF;
    }
    bool brain_save(const std::string&key,const StoryProposal&p,int v){
        if(v<ST_BRAIN_PRESENT||v>ST_BRAIN_UNSURE||p.place<0||p.place>=WP_COUNT)return false;
        return query("INSERT INTO hearing_brain_verdict VALUES("+literal(key)+","+std::to_string(p.ms)+","+std::to_string(p.place)+","+std::to_string(v)+")");
    }
    bool brain_annotate(const std::string&key,Preview&preview){
        bool on=false;if(!brain_enabled(key,on))return false;
        preview.brain_on=on;preview.brain_pending=0;
        std::string sig;if(on&&!get("SELECT signature FROM hearing_brain_meta WHERE book="+literal(key),sig))return false;
        bool current=sig.rfind(std::string(brain::version)+"/",0)==0;
        for(auto&p:preview.proposals){
            p.brain=ST_BRAIN_OFF;if(!on)continue;
            int v=0;if(current&&!brain_get(key,p,v))return false;
            p.brain=v?v:ST_BRAIN_UNSURE;if(!v)++preview.brain_pending;
        }
        return true;
    }
    bool load(const std::string&key,unsigned idx,std::string&body,unsigned&dropped,bool&found){
        auto where=" WHERE book="+literal(key)+" AND idx="+std::to_string(idx);std::string n,length;
        found=false;if(!get("SELECT dropped FROM hearing_chunks"+where,n))return false;
        if(n.empty())return true;
        char*end=nullptr;auto d=strtoul(n.c_str(),&end,10);if(*end||d>UINT32_MAX)return false;
        dropped=(unsigned)d;found=true;if(!get("SELECT length(CAST(body AS BLOB)) FROM hearing_chunks"+where,length)||length.empty()||strtoull(length.c_str(),nullptr,10)>ST_TRANSCRIPT_BYTES)return false;return get("SELECT body FROM hearing_chunks"+where,body);
    }
    bool prefix(const std::string&key,const std::vector<Chunk>&p,Prefix&out){
        for(unsigned i=0;i<p.size();i++){
            std::string body;unsigned dropped=0;bool found=false;
            if(!load(key,i,body,dropped,found))return false;
            if(!found)break;
            if(!out.append(p,body,dropped))return false;
        }
        return true;
    }
    // Read a consistent saved prefix, including M3 caches that precede this UI.
    bool saved(const std::string&key,unsigned duration,std::vector<Chunk>&p,Prefix&out){
        if(!query("BEGIN"))return false;
        std::string sig;bool ok=get("SELECT signature FROM hearing_meta WHERE book="+literal(key),sig);
        if(ok&&!sig.empty()){p=cached_plan(sig,duration);ok=!p.empty()&&prefix(key,p,out);}
        if(ok&&query("COMMIT"))return true;query("ROLLBACK");return false;
    }
    bool save(const std::string&key,unsigned idx,const std::string&body,unsigned dropped){
        if(body.size()>ST_TRANSCRIPT_BYTES)return false;
        return query("INSERT INTO hearing_chunks VALUES("+literal(key)+","+std::to_string(idx)+","+literal(body)+","+std::to_string(dropped)+")");
    }
};
}
