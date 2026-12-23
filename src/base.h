#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <shellapi.h>
#include <shlobj.h>
#include <strsafe.h>
#include <algorithm>
#include <string>
#include <vector>
#include <cwctype>
#include <cstdio>
#include <utility>

using Str = std::wstring;
using Names = std::vector<Str>;
using Stamp = unsigned long long;
struct Handle {
    HANDLE h = nullptr;
    Handle() = default;
    explicit Handle(HANDLE v) : h(v==INVALID_HANDLE_VALUE ? nullptr : v) {}
    ~Handle(){ reset(); }
    Handle(const Handle&)=delete;
    Handle& operator=(const Handle&)=delete;
    Handle(Handle&& o) noexcept : h(std::exchange(o.h,nullptr)) {}
    Handle& operator=(Handle&& o) noexcept {
        if(this!=&o){reset(); h=std::exchange(o.h,nullptr);} return *this;
    }
    void reset(HANDLE v=nullptr){if(h)CloseHandle(h); h=v;}
    explicit operator bool()const{return h!=nullptr;}
};
inline bool eq(const Str& a,const wchar_t* b){return _wcsicmp(a.c_str(),b)==0;}
inline bool contains(const Names& names,const Str& name){
    for(auto& n:names)if(eq(name,n.c_str()))return true;
    return false;
}
inline Str lower(Str a){for(auto& c:a)c=static_cast<wchar_t>(towlower(c));return a;}
inline Str basenameOf(const Str& s){return s.substr(s.find_last_of(L"\\/")+1);}
inline Stamp ftime(FILETIME f){return (Stamp(f.dwHighDateTime)<<32)|f.dwLowDateTime;}
inline Stamp born(HANDLE p){
    FILETIME a{},b{},c{},d{};
    return GetProcessTimes(p,&a,&b,&c,&d)?ftime(a):0;
}
inline Str pathOf(HANDLE p){
    wchar_t buf[2048]; DWORD len=ARRAYSIZE(buf);
    return QueryFullProcessImageNameW(p,0,buf,&len)?Str(buf,len):L"";
}
inline Str selfPath(){return pathOf(GetCurrentProcess());}
inline Str folder(){Str x=selfPath();return x.substr(0,x.find_last_of(L'\\'));}
inline std::string utf8(const Str& s){
    int n=WideCharToMultiByte(CP_UTF8,0,s.c_str(),-1,nullptr,0,nullptr,nullptr);
    if(n<1)return {};
    std::string buf(n,'\0');WideCharToMultiByte(CP_UTF8,0,s.c_str(),-1,buf.data(),n,nullptr,nullptr);
    buf.pop_back();return buf;
}
inline bool writeBytes(HANDLE f,const std::string& s){
    DWORD n=0;return WriteFile(f,s.data(),DWORD(s.size()),&n,nullptr)&&n==s.size();
}
struct Config {
    bool dynamic=true,log=true,minimize=true,adaptive=true,stagger=true,memory=true,memoryStagger=true;
    int cap=15,shellCap=5;
    Names games,excluded;
};
// Deliberately small schema. Invalid settings never replace the last good config.
class SettingsReader {
    const Str& s;
    size_t i=0;
    bool take(wchar_t c){
        while(i<s.size() && iswspace(s[i]))++i;
        if(i==s.size()||s[i]!=c)return false;
        ++i;return true;
    }
    bool word(Str& out){
        if(!take('"'))return false;
        while(i<s.size()){
            wchar_t c=s[i++];
            if(c=='"')return true;
            if(c<32||c=='\\'||out.size()>=200)return false;
            out+=c;
        }
        return false;
    }
    bool flag(bool& out){
        while(i<s.size()&&iswspace(s[i]))++i;
        if(s.compare(i,4,L"true")==0){out=true;i+=4;return true;}
        if(s.compare(i,5,L"false")==0){out=false;i+=5;return true;}
        return false;
    }
    bool list(Names& v){
        if(!take('['))return false;
        if(take(']'))return true;
        do{
            Str n;
            if(!word(n)||n.size()<=4||!eq(n.substr(n.size()-4),L".exe")||
               n.find_first_of(L"/\\:*?\"<>|")!=Str::npos||v.size()>=64)return false;
            v.push_back(lower(n));
        }while(take(','));
        return take(']');
    }
public:
    explicit SettingsReader(const Str& s_):s(s_){}
    bool parse(Config& out){
        Config t;Names seen;
        if(!take('{'))return false;
        do{
            Str key;
            if(!word(key)||contains(seen,key)||!take(':'))return false;
            seen.push_back(key);
            if(key==L"dynamicDetection"){if(!flag(t.dynamic))return false;}
            else if(key==L"logEnabled"){if(!flag(t.log))return false;}
            else if(key==L"extraGames"){if(!list(t.games))return false;}
            else if(key==L"excludeTools"){if(!list(t.excluded))return false;}
            else if(key==L"memoryAware"){if(!flag(t.memory))return false;}
            else if(key==L"memoryStagger"){if(!flag(t.memoryStagger))return false;}
            else if(key==L"adaptiveBudget"){if(!flag(t.adaptive))return false;}
            else if(key==L"staggerHeavyTasks"){if(!flag(t.stagger))return false;}
            else if(key==L"minimizeCodex"){if(!flag(t.minimize))return false;}
            else if(key==L"cpuCapPercent"||key==L"powerShellCapPercent"){
                while(i<s.size()&&iswspace(s[i]))++i;
                size_t start=i;int n=0;
                while(i<s.size()&&s[i]>='0'&&s[i]<='9'){
                    if(i-start>=2)return false;
                    n=n*10+s[i++]-'0';
                }
                if(i==start||(i-start>1&&s[start]=='0')||n>80)return false;
                if(key==L"cpuCapPercent"){
                    if(n>0&&n<5)return false;
                    t.cap=n;
                }else{
                    if(n>0&&(n<2||n>40))return false;
                    t.shellCap=n;
                }
            }else return false;
        }while(take(','));
        if(!take('}'))return false;
        while(i<s.size()&&iswspace(s[i]))++i;
        if(i!=s.size())return false;
        // Accept unmodified v1.0 settings. Never accept a truncated base profile.
        for(auto k:{L"dynamicDetection",L"logEnabled",L"cpuCapPercent",L"extraGames",L"excludeTools"})
            if(!contains(seen,k))return false;
        out=std::move(t);return true;
    }
};
inline bool loadSettings(Config& out){
    Str path=folder()+L"\\config.json";
    Handle f(CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                        nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr));
    if(!f){if(GetLastError()!=ERROR_FILE_NOT_FOUND)return false;out=Config{};return true;}
    DWORD n=GetFileSize(f.h,nullptr),got=0;if(!n||n>16384)return false;
    std::string raw(n,'\0');
    if(!ReadFile(f.h,raw.data(),n,&got,nullptr)||got!=n)return false;
    Str s(n,L'\0');int m=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,raw.data(),int(n),s.data(),int(n));
    if(m<1)return false;
    s.resize(m);
    if(s[0]==0xfeff)s.erase(0,1);
    return SettingsReader(s).parse(out);
}
inline void logLine(const Config& c,const Str& text){
    if(!c.log)return;
    Str dir=folder()+L"\\logs";CreateDirectoryW(dir.c_str(),nullptr);
    Str path=dir+L"\\events.log";
    WIN32_FILE_ATTRIBUTE_DATA d{};
    if(GetFileAttributesExW(path.c_str(),GetFileExInfoStandard,&d)&&
       (d.nFileSizeHigh||d.nFileSizeLow>=65536))
        MoveFileExW(path.c_str(),(path+L".1").c_str(),MOVEFILE_REPLACE_EXISTING);
    Handle f(CreateFileW(path.c_str(),FILE_APPEND_DATA,FILE_SHARE_READ,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr));
    if(!f)return;
    SYSTEMTIME t{};GetLocalTime(&t);wchar_t timestamp[48]{};
    StringCchPrintfW(timestamp,ARRAYSIZE(timestamp),L"%04d-%02d-%02d %02d:%02d:%02d  ",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond);
    writeBytes(f.h,utf8(timestamp+text+L"\r\n"));
}
