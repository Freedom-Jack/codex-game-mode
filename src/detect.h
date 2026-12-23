#pragma once
#include "base.h"
#include "steam.h"

struct Proc {DWORD id,pp;Str name;};
using Table=std::vector<Proc>;
inline bool sameSession(DWORD id){
    static const DWORD me=[](){DWORD s=0;ProcessIdToSessionId(GetCurrentProcessId(),&s);return s;}();
    DWORD other=0;return ProcessIdToSessionId(id,&other)&&other==me;
}
inline bool snapshot(Table& t){
    Handle snap(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0));
    PROCESSENTRY32W e{};e.dwSize=sizeof(e);
    if(!snap||!Process32FirstW(snap.h,&e))return false;
    t.clear();t.reserve(512);
    do{t.push_back({e.th32ProcessID,e.th32ParentProcessID,lower(e.szExeFile)});}
    while(Process32NextW(snap.h,&e));
    return GetLastError()==ERROR_NO_MORE_FILES;
}
inline const Proc* findProc(const Table& t,DWORD id){
    for(auto& p:t)if(p.id==id)return &p;
    return nullptr;
}
inline bool wuIdentity(const Str& parent,const Str& path,const Str& title){
    return parent==L"wuthering waves.exe"||path.find(L"\\wuthering waves game\\")!=Str::npos||
           path.find(L"\\wuthering waves\\")!=Str::npos||title==L"鸣潮"||title==L"鳴潮"||
           title==L"wuthering waves";
}
inline bool engineClass(const Str& c){return c==L"UnityWndClass"||c==L"UnrealWindow"||
    c==L"UnrealWindowClass"||c==L"UnrealEngine"||c==L"UE4Window"||c==L"UE5Window";}
inline bool coversMonitor(RECT a,RECT b){
    return a.left<=b.left+2&&a.top<=b.top+2&&a.right>=b.right-2&&a.bottom>=b.bottom-2;
}
inline DWORD windowPid(HWND h){DWORD id=0;if(h)GetWindowThreadProcessId(h,&id);return id;}
enum class Game {None,Azur,Waves,Custom,Steam,Fullscreen,Manual};
struct Detector {
    steam::Catalog library;
    HWND dynamicWindow=nullptr;
    DWORD dynamicId=0,gameId=0;
    Game found(DWORD id,Game name){gameId=id;return name;}
    // Title is inspected only for the ambiguous UE executable, never logged.
    static BOOL CALLBACK matchWindow(HWND w,LPARAM arg){
        if(windowPid(w)==DWORD(arg)&&IsWindowVisible(w)){
            wchar_t title[96]{};GetWindowTextW(w,title,ARRAYSIZE(title));
            if(wuIdentity(L"",L"",lower(title)))return FALSE;
        }
        return TRUE;
    }
    Game detect(const Table& t,const Config& cfg){
        gameId=0;
        for(auto& p:t){
            if(p.name==L"azurpromilia.exe"&&sameSession(p.id))return found(p.id,Game::Azur);
            if(p.name==L"client-win64-shipping.exe"&&sameSession(p.id)){
                auto parent=findProc(t,p.pp);
                if(parent&&wuIdentity(parent->name,L"",L""))return found(p.id,Game::Waves);
                Handle query(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,p.id));
                if((query&&wuIdentity(L"",lower(pathOf(query.h)),L""))||
                   !EnumWindows(matchWindow,LPARAM(p.id)))return found(p.id,Game::Waves);
            }
            if(contains(cfg.games,p.name)&&sameSession(p.id))return found(p.id,Game::Custom);
        }
        if(!cfg.dynamic){dynamicWindow=nullptr;return Game::None;}
        if(library.active())return found(library.id,Game::Steam);
        // Keep protection when the user Alt-Tabs. A new window needs a new full-screen match.
        if(dynamicWindow&&windowPid(dynamicWindow)==dynamicId&&findProc(t,dynamicId))return found(dynamicId,Game::Fullscreen);
        dynamicWindow=nullptr;
        HWND w=GetForegroundWindow();DWORD pid=windowPid(w);
        if(!w||!pid||!IsWindowVisible(w)||IsIconic(w))return Game::None;
        auto foreground=findProc(t,pid);
        if(!foreground||!steam::gameImage(foreground->name))return Game::None;
        wchar_t cls[80]{};GetClassNameW(w,cls,ARRAYSIZE(cls));
        if(!engineClass(cls))return Game::None;
        RECT r{};MONITORINFO mi{};mi.cbSize=sizeof(mi);
        if(!GetWindowRect(w,&r)||!GetMonitorInfoW(MonitorFromWindow(w,MONITOR_DEFAULTTONULL),&mi)||
           !coversMonitor(r,mi.rcMonitor))return Game::None;
        dynamicWindow=w;dynamicId=pid;return found(dynamicId,Game::Fullscreen);
    }
};

enum class Role {None,Desktop,Agent,Shell,Tool,Helper};
inline bool productPath(const Str& path){
    return path.find(L"\\windowsapps\\openai.codex_")!=Str::npos&&
           path.find(L"\\app\\")!=Str::npos;
}
inline Role rootRole(const Str& name,const Str& path){
    if(name==L"chatgpt.exe"&&productPath(path))return Role::Desktop;
    if(name==L"codex.exe"&&(productPath(path)||path.find(L"\\@openai\\codex")!=Str::npos||
       path.find(L"\\.codex\\bin\\")!=Str::npos))return Role::Agent;
    return Role::None;
}
inline Role childRole(Role parent,const Str& name){
    if(parent==Role::None||parent==Role::Helper||parent==Role::Desktop)return Role::None;
    static const Names shell={L"pwsh.exe",L"powershell.exe",L"cmd.exe",L"bash.exe",L"sh.exe"};
    static const Names tools={L"cl.exe",L"link.exe",L"clang.exe",L"clang++.exe",L"clang-cl.exe",L"gcc.exe",
        L"g++.exe",L"cc1.exe",L"cc1plus.exe",L"cmake.exe",L"ninja.exe",L"make.exe",L"msbuild.exe",
        L"dotnet.exe",L"cargo.exe",L"rustc.exe",L"javac.exe",L"go.exe",L"compile.exe",L"pytest.exe",
        L"ruff.exe",L"mypy.exe",L"esbuild.exe",L"tsc.exe",L"pnpm.exe",L"uv.exe",L"deno.exe",L"bun.exe"};
    static const Names helper={L"rg.exe",L"git.exe",L"node_repl.exe",L"codex-code-mode-host.exe",
        L"chrome-headless-shell.exe",L"chromedriver.exe",L"msedgedriver.exe"};
    if(contains(shell,name))return Role::Shell;
    if(contains(tools,name))return Role::Tool;
    if(name==L"python.exe"||name==L"node.exe")
        return parent==Role::Shell||parent==Role::Tool?Role::Tool:Role::None;
    if(contains(helper,name))return Role::Helper;
    return Role::None; // Unknown branches (including pythonw, browsers, services) stop here.
}
inline bool powerShellImage(const Str& n){return n==L"pwsh.exe"||n==L"powershell.exe";}
struct Target {DWORD pid; Stamp start;Role role;bool metered=false;bool powerShell=false;};
inline std::vector<Target> descendants(const Table& t,const Config& cfg,std::vector<Target> out){
    for(size_t i=0;i<out.size()&&out.size()<384;++i){
        const auto parent=out[i];
        if(parent.role==Role::Desktop||parent.role==Role::Helper)continue;
        for(auto& p:t){
            if(p.pp!=parent.pid||p.id==GetCurrentProcessId()||contains(cfg.excluded,p.name))continue;
            Role r=childRole(parent.role,p.name);if(r==Role::None||!sameSession(p.id))continue;
            Handle h(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,p.id));if(!h)continue;
            Stamp start=born(h.h);
            // Reject PID reuse and snapshot races. Do not traverse unrelated branches.
            if(start<parent.start||basenameOf(lower(pathOf(h.h)))!=p.name)continue;
            if(std::none_of(out.begin(),out.end(),[&](const Target& a){return a.pid==p.id;}))
                out.push_back({p.id,start,r,p.name==L"python.exe"||p.name==L"node.exe"||p.name==L"uv.exe",r==Role::Shell&&powerShellImage(p.name)});
        }
    }
    out.erase(std::remove_if(out.begin(),out.end(),[&](const Target& a){
        auto p=findProc(t,a.pid);return p&&contains(cfg.excluded,p->name);}),out.end());
    return out;
}
inline std::vector<Target> classify(const Table& t,const Config& cfg){
    std::vector<Target> roots;roots.reserve(48);
    for(auto& p:t){
        if((p.name!=L"codex.exe"&&p.name!=L"chatgpt.exe")||!sameSession(p.id))continue;
        Handle h(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,p.id));if(!h)continue;
        Str path=lower(pathOf(h.h));Role r=rootRole(p.name,path);Stamp start=born(h.h);
        if(r!=Role::None&&start&&p.name==basenameOf(path))roots.push_back({p.id,start,r});
    }
    return descendants(t,cfg,std::move(roots));
}
