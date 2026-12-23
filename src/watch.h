#pragma once
#include "detect.h"
#include <winternl.h>
#include <unordered_map>

// A hint cannot authorize a change. Only normal classification, with path,
// current session, ancestry and birth time checks, can supply new targets.
class Watch {
    struct Basic {
        ULONG next;
        HANDLE pid,parent;
        ULONG64 sequence;
        UNICODE_STRING image;
    };
    using Query=NTSTATUS(NTAPI*)(SYSTEM_INFORMATION_CLASS,PVOID,ULONG,PULONG);
    std::vector<BYTE> buffer;
    std::unordered_map<DWORD,Role> seen;
    bool fallback=false;
    unsigned pulse=0;
    bool relevant(DWORD pid,DWORD parent,const wchar_t* image,size_t count,const Config& cfg)const{
        auto p=seen.find(parent);
        if(p==seen.end()||seen.count(pid)||pid==GetCurrentProcessId()||
           p->second==Role::Desktop||p->second==Role::Helper)return false;
        Str name=lower(Str(image,count));
        Role r=childRole(p->second,name);
        return (r==Role::Shell||r==Role::Tool)&&!contains(cfg.excluded,name);
    }
    bool basic(const Config& cfg,bool& hint,Table* result,bool force){
        static auto fn=[](){
            auto p=GetProcAddress(GetModuleHandleW(L"ntdll.dll"),"NtQuerySystemInformation");
            Query q=nullptr;static_assert(sizeof(q)==sizeof(p));memcpy(&q,&p,sizeof(q));return q;
        }();
        if(!fn)return false;
        if(buffer.empty())buffer.resize(65536);
        ULONG n=0;
        // SystemBasicProcessInformation (Win11 26100.4770 and later).
        for(int attempt=0;attempt<3;++attempt){
            NTSTATUS ret=fn(static_cast<SYSTEM_INFORMATION_CLASS>(252),buffer.data(),ULONG(buffer.size()),&n);
            if(ret<0){
                if(n<=buffer.size()||n>1024*1024)return false;
                buffer.resize(n+16384);continue;
            }
            if(n>buffer.size())return false;
            size_t offset=0;
            while(offset+sizeof(Basic)<=n){
                auto b=reinterpret_cast<const Basic*>(buffer.data()+offset);
                size_t bytes=b->next?b->next:n-offset;
                if(bytes<sizeof(Basic)||bytes>n-offset)return false;
                if(b->image.Length){
                    ULONG_PTR start=reinterpret_cast<ULONG_PTR>(buffer.data());
                    ULONG_PTR s=reinterpret_cast<ULONG_PTR>(b->image.Buffer);
                    if((s&1)||(b->image.Length&1)||s<start||s-start>n||
                       b->image.Length>n-(s-start))return false;
                    if(!force&&!hint&&relevant(HandleToULong(b->pid),HandleToULong(b->parent),b->image.Buffer,
                                b->image.Length/sizeof(wchar_t),cfg))hint=true;
                }
                if(!b->next){
                    if(result&&(force||hint)){
                        // All record spans and image pointers have been checked.
                        // Reuse this exact snapshot for the normal ancestry checks.
                        result->clear();result->reserve(512);
                        size_t pos=0;
                        for(;;){
                            auto row=reinterpret_cast<const Basic*>(buffer.data()+pos);
                            if(row->image.Length)
                                result->push_back({HandleToULong(row->pid),HandleToULong(row->parent),
                                    lower(Str(row->image.Buffer,row->image.Length/sizeof(wchar_t)))});
                            if(!row->next)break;
                            pos+=row->next;
                        }
                        if(result->empty())return false;
                    }
                    return true;
                }
                if(b->next%alignof(Basic))return false;
                offset+=b->next;
            }
            return false;
        }
        return false;
    }
public:
    static constexpr UINT interval=300;
    UINT period()const{return fallback?3*interval:interval;}
    void reset(const std::vector<Target>& targets,const Table* snapshotTaken=nullptr){
        seen.clear();
        for(const auto& t:targets)seen[t.pid]=t.role;
        // Don't keep waking the full scan for a child we could not validate.
        // A hint has no control rights. A regular refresh rechecks every path.
        if(snapshotTaken)for(const auto& p:*snapshotTaken){
            auto it=seen.find(p.pp);
            if(it!=seen.end()&&it->second!=Role::None&&!seen.count(p.id))seen.emplace(p.id,Role::None);
        }
        pulse=0;
    }
    bool full(const Config& cfg,Table& table){
        bool ignored=false;
        if(!fallback&&basic(cfg,ignored,&table,true))return true;
        fallback=true;
        std::vector<BYTE>().swap(buffer);
        return snapshot(table);
    }
    bool changed(const Config& cfg,Table* fresh=nullptr){
        if(seen.empty())return false;
        bool hint=false;
        if(!fallback){
            if(basic(cfg,hint,fresh,false))return hint;
            fallback=true;
            std::vector<BYTE>().swap(buffer);
        }
        if(++pulse%3)return false;
        Table local;Table& table=fresh?*fresh:local;
        if(snapshot(table))for(auto& p:table)
            if(relevant(p.id,p.pp,p.name.c_str(),p.name.size(),cfg))return true;
        return false;
    }
};
