#pragma once
#include "base.h"

// Read only the Steam library index and installation manifests, never account
// data. No recursive scans, app-name database, Steam client or network needed.
namespace steam {
inline Str path(Str v){
    std::replace(v.begin(),v.end(),L'/',L'\\');
    while(!v.empty()&&v.back()==L'\\')v.pop_back();
    return v;
}
inline bool local(const Str& v){
    if(v.size()<3||v[1]!=L':'||v[2]!=L'\\'||!iswalpha(v[0]))return false;
    wchar_t drive[]={v[0],L':',L'\\',0};
    return GetDriveTypeW(drive)==DRIVE_FIXED;
}
inline Str readFile(const Str& p){
    Handle h(CreateFileW(p.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                        nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr));
    if(!h)return {};
    DWORD n=GetFileSize(h.h,nullptr),got=0;
    if(!n||n>2097152)return {};
    std::string raw(n,0);if(!ReadFile(h.h,raw.data(),n,&got,nullptr)||got!=n)return {};
    Str out(n,0);int len=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,raw.data(),int(n),out.data(),int(n));
    if(!len)return {};
    out.resize(len);if(out[0]==0xfeff)out.erase(0,1);
    return out;
}
// Steam KeyValues text. Read a quoted field at the requested nesting level.
inline Names fields(const Str& text,const Str& key,int level){
    Names out;int depth=0;Str pending;
    for(size_t i=0;i<text.size();){
        wchar_t c=text[i++];
        if(iswspace(c))continue;
        if(c=='/'&&i<text.size()&&text[i]=='/'){
            while(i<text.size()&&text[i]!='\n')++i;
            continue;
        }
        if(c=='{'||c=='}'){
            pending.clear();depth+=c=='{'?1:-1;if(depth<0||depth>32)return {};
            continue;
        }
        if(c!='"')return {};
        Str value;
        while(i<text.size()&&text[i]!='"'){
            wchar_t x=text[i++];
            if(!x)return {};
            if(x=='\\'&&i<text.size()&&(text[i]=='\\'||text[i]=='"'))x=text[i++];
            value+=x;
        }
        if(i==text.size())return {};
        ++i;
        if(pending.empty()){pending=std::move(value);continue;}
        if(depth==level&&eq(key,pending.c_str()))out.push_back(std::move(value));
        pending.clear();
    }
    if(depth!=0)return {};
    return out;
}
inline Str first(const Str& text,const Str& key){
    auto list=fields(text,key,1);return list.empty()?Str{}:list.front();
}
inline Str installation(const Str& text){
    const Str id=first(text,L"appid");
    if(id.empty()||id.find_first_not_of(L"0123456789")!=Str::npos||
       id==L"228980"||id==L"431960"||id==L"250820"||id==L"1826330"||id==L"1905180")return {};
    Str leaf=first(text,L"installdir");
    if(leaf.empty()||leaf==L"."||leaf==L".."||leaf.find_first_of(L"\\/:*?\"<>|")!=Str::npos)return {};
    return leaf;
}
inline bool gameImage(const Str& full){
    Str name=lower(basenameOf(full));
    if(name.size()<5||name.substr(name.size()-4)!=L".exe")return false;
    static const Names noise={L"launcher",L"unins",L"anti-cheat",L"anticheat",L"crash",L"redist",L"setup",
        L"diagnostic",L"installer",L"wallpaper",L"cefsubprocess",L"cefhelper",L"webhelper",L"workshoputility"};
    for(auto& x:noise)if(name.find(x)!=Str::npos)return false;
    return name!=L"ffmpeg.exe"&&name!=L"ffprobe.exe"&&name!=L"createdump.exe";
}
inline bool inside(const Names& roots,const Str& process){
    if(!gameImage(process))return false;
    for(auto& prefix:roots){
        if(process.size()>prefix.size()&&CompareStringOrdinal(process.data(),int(prefix.size()),
           prefix.data(),int(prefix.size()),TRUE)==CSTR_EQUAL)return true;
    }
    return false;
}
inline Str home(){
    wchar_t p[2048]{};DWORD bytes=sizeof(p);
    if(RegGetValueW(HKEY_CURRENT_USER,L"Software\\Valve\\Steam",L"SteamPath",RRF_RT_REG_SZ,
                    nullptr,p,&bytes)!=ERROR_SUCCESS){
        bytes=sizeof(p);
        if(RegGetValueW(HKEY_LOCAL_MACHINE,L"SOFTWARE\\Valve\\Steam",L"InstallPath",
            RRF_RT_REG_SZ|RRF_SUBKEY_WOW6432KEY,nullptr,p,&bytes)!=ERROR_SUCCESS)return {};
    }
    return path(p);
}
struct Catalog {
    Names roots;
    ULONGLONG until=0;
    HWND last=nullptr;
    DWORD id=0;
    void scan(const Str& base){
        roots.clear();
        if(!local(base+L"\\"))return;
        Names libraries{base};
        Str index=readFile(base+L"\\steamapps\\libraryfolders.vdf");
        for(auto& source:fields(index,L"path",2)){
            Str dir=path(source);
            if(local(dir+L"\\")&&!contains(libraries,dir)&&libraries.size()<32)libraries.push_back(dir);
        }
        for(auto& d:libraries){
            Str apps=d+L"\\steamapps\\";
            WIN32_FIND_DATAW entry{};
            HANDLE h=FindFirstFileW((apps+L"appmanifest_*.acf").c_str(),&entry);
            if(h==INVALID_HANDLE_VALUE)continue;
            do{
                if(entry.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))continue;
                Str dir=installation(readFile(apps+entry.cFileName));
                if(!dir.empty())roots.push_back(apps+L"common\\"+dir+L"\\");
            }while(FindNextFileW(h,&entry));
            FindClose(h);
        }
    }
    static DWORD owner(HWND w){DWORD pid=0;if(w)GetWindowThreadProcessId(w,&pid);return pid;}
    bool match(HWND w){
        if(!w||!IsWindowVisible(w)||IsIconic(w)||GetWindow(w,GW_OWNER)||
            (GetWindowLongPtrW(w,GWL_EXSTYLE)&WS_EX_TOOLWINDOW))return false;
        RECT r{};
        if(!GetClientRect(w,&r)||r.right<320||r.bottom<180)return false;
        DWORD pid=owner(w);if(!pid)return false;
        Handle p(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid));
        if(!p||!inside(roots,pathOf(p.h)))return false;
        id=pid;last=w;return true;
    }
    static BOOL CALLBACK visit(HWND w,LPARAM data){
        auto self=reinterpret_cast<Catalog*>(data);
        return self->match(w)?FALSE:TRUE;
    }
    bool active(){
        if(last&&owner(last)==id&&(IsWindowVisible(last)||IsIconic(last)))return true;
        last=nullptr;
        bool refresh=GetTickCount64()>=until;
        if(refresh){
            scan(home());until=GetTickCount64()+300000;
        }
        if(roots.empty())return false;
        if(match(GetForegroundWindow()))return true;
        if(refresh)EnumWindows(visit,reinterpret_cast<LPARAM>(this));
        return last!=nullptr;
    }
};
}
