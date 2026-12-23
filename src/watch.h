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
    bool basic(const Config& cfg,bool& hint){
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
                    if(relevant(HandleToULong(b->pid),HandleToULong(b->parent),b->image.Buffer,
                                b->image.Length/sizeof(wchar_t),cfg)){hint=true;return true;}
                }
                if(!b->next)return true;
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
    void reset(const std::vector<Target>& targets){
        seen.clear();
        for(const auto& t:targets)seen[t.pid]=t.role;
        pulse=0;
    }
    bool changed(const Config& cfg){
        if(seen.empty())return false;
        bool hint=false;
        if(!fallback){
            if(basic(cfg,hint))return hint;
            fallback=true;
            std::vector<BYTE>().swap(buffer);
        }
        if(++pulse%3)return false;
        Table table;
        if(snapshot(table))for(auto& p:table)
            if(relevant(p.id,p.pp,p.name.c_str(),p.name.size(),cfg))return true;
        return false;
    }
};
