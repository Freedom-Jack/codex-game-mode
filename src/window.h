#pragma once
#include "detect.h"

// Shared with the recovery process. Only the exact window minimized by us may
// be restored. A user restore, a replaced process or a closed window wins.
struct OwnedWindow {
    PVOID handle;
    DWORD pid,tid;
    Stamp start;
};
inline bool sameWindow(const OwnedWindow& record){
    auto w=static_cast<HWND>(record.handle);
    DWORD pid=0;
    if(!w||GetWindowThreadProcessId(w,&pid)!=record.tid||pid!=record.pid)return false;
    Handle p(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid));
    return p&&born(p.h)==record.start;
}
inline bool restoreDesktop(OwnedWindow& record){
    if(!record.handle)return true;
    if(sameWindow(record)){
        auto w=static_cast<HWND>(record.handle);
        if(IsWindowVisible(w)&&IsIconic(w)&&!ShowWindowAsync(w,SW_SHOWNOACTIVATE))return false;
    }
    InterlockedExchangePointer(&record.handle,nullptr);
    return true;
}
struct Candidate {
    const std::vector<Target>& targets;
    HWND window=nullptr;
    DWORD pid=0;
    Stamp start=0;
    long long area=0;
    static BOOL CALLBACK visit(HWND w,LPARAM l){
        auto& c=*reinterpret_cast<Candidate*>(l);
        if(!IsWindowVisible(w)||IsIconic(w)||!IsWindowEnabled(w)||GetWindow(w,GW_OWNER))return TRUE;
        DWORD id=windowPid(w);
        auto it=std::find_if(c.targets.begin(),c.targets.end(),[id](auto& t){
            return t.role==Role::Desktop&&id==t.pid;
        });
        if(it==c.targets.end())return TRUE;
        LONG_PTR style=GetWindowLongPtrW(w,GWL_STYLE),ext=GetWindowLongPtrW(w,GWL_EXSTYLE);
        if(!(style&WS_MINIMIZEBOX)||(ext&(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE)))return TRUE;
        wchar_t cls[80]{};GetClassNameW(w,cls,ARRAYSIZE(cls));
        if(wcsncmp(cls,L"Chrome_WidgetWin_",17)!=0)return TRUE;
        RECT r{};
        if(!GetWindowRect(w,&r)||r.right-r.left<480||r.bottom-r.top<240)return TRUE;
        long long area=1LL*(r.right-r.left)*(r.bottom-r.top);
        if(area>c.area){
            c.area=area;c.window=w;c.pid=id;c.start=it->start;
        }
        return TRUE;
    }
};
struct FocusGate {
    DWORD last=0;
    ULONGLONG since=0;
    bool tried=false;
    bool ready(DWORD game,DWORD foreground,ULONGLONG now){
        if(tried)return false;
        if(!game||foreground!=game){last=0;return false;}
        if(game!=last){last=game;since=now;return false;}
        if(now-since<1500)return false;
        tried=true;return true;
    }
};
struct DesktopPolicy {
    FocusGate gate;
    ULONGLONG issued=0;
    void tick(OwnedWindow& record,const std::vector<Target>& targets,DWORD game){
        ULONGLONG now=GetTickCount64();
        if(record.handle){
            if(now-issued>1200&&(!IsIconic(static_cast<HWND>(record.handle))||!sameWindow(record)))
                InterlockedExchangePointer(&record.handle,nullptr);
            return;
        }
        if(gate.tried)return;
        HWND fg=GetForegroundWindow();
        if(!gate.ready(game,windowPid(fg),now))return;
        Candidate c{targets};
        EnumWindows(Candidate::visit,reinterpret_cast<LPARAM>(&c));
        if(!c.window||fg==c.window||game==c.pid||IsIconic(c.window))return;
        record.pid=c.pid;record.start=c.start;
        record.tid=GetWindowThreadProcessId(c.window,nullptr);
        InterlockedExchangePointer(&record.handle,c.window);
        if(!sameWindow(record)||GetForegroundWindow()!=fg||windowPid(fg)!=game||
            IsIconic(c.window)||!ShowWindowAsync(c.window,SW_SHOWMINNOACTIVE)){
            InterlockedExchangePointer(&record.handle,nullptr);
        }else issued=now;
    }
};
