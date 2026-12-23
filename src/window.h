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
    bool already=false;
    static BOOL CALLBACK visit(HWND w,LPARAM l){
        auto& c=*reinterpret_cast<Candidate*>(l);
        if(!IsWindowVisible(w)||GetWindow(w,GW_OWNER))return TRUE;
        DWORD id=windowPid(w);
        auto it=std::find_if(c.targets.begin(),c.targets.end(),[id](auto& t){
            return t.role==Role::Desktop&&id==t.pid;
        });
        if(it==c.targets.end())return TRUE;
        LONG_PTR style=GetWindowLongPtrW(w,GWL_STYLE),ext=GetWindowLongPtrW(w,GWL_EXSTYLE);
        if(!(style&WS_MINIMIZEBOX)||(ext&(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE)))return TRUE;
        wchar_t cls[80]{};GetClassNameW(w,cls,ARRAYSIZE(cls));
        if(wcsncmp(cls,L"Chrome_WidgetWin_",17)!=0)return TRUE;
        if(IsIconic(w)){c.already=true;return TRUE;}
        if(!IsWindowEnabled(w))return TRUE;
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
    unsigned attempts=0;
    ULONGLONG retryAt=0;
    void failure(ULONGLONG now){
        if(attempts>=3)return;
        tried=false;retryAt=now+(attempts==1?1800:3600);
    }
    bool ready(DWORD game,DWORD foreground,ULONGLONG now){
        if(tried)return false;
        if(!game||foreground!=game){last=0;return false;}
        if(game!=last){last=game;since=now;return false;}
        if(now-since<1500||now<retryAt)return false;
        ++attempts;tried=true;return true;
    }
};
struct DesktopPolicy {
    FocusGate gate;
    ULONGLONG issued=0,verified=0;
    bool confirmed=false,activated=false;
    const wchar_t* state=L"wait";
    void failed(ULONGLONG now){
        gate.failure(now);
        state=gate.tried?L"failed":L"retry";
    }
    void focus(const OwnedWindow& record,HWND fg){
        if(record.handle&&fg==record.handle)activated=true;
        if(!record.handle&&!gate.tried&&windowPid(fg)!=gate.last)gate.last=0;
    }
    void tick(OwnedWindow& record,const std::vector<Target>& targets,DWORD game){
        ULONGLONG now=GetTickCount64();
        if(record.handle){
            HWND w=static_cast<HWND>(record.handle);
            if(IsIconic(w)){
                if(!verified||now-verified>=3000){
                    if(!sameWindow(record)){
                        InterlockedExchangePointer(&record.handle,nullptr);
                        state=L"closed";return;
                    }
                    verified=now;
                }
                confirmed=true;state=L"hidden";return;
            }
            // A confirmed minimize followed by a restore belongs to the user.
            if(confirmed||activated||GetForegroundWindow()==w){
                state=L"reopened";
            }else if(now-issued<1500)return;
            else failed(now);
            InterlockedExchangePointer(&record.handle,nullptr);
            return;
        }
        if(gate.tried)return;
        HWND fg=GetForegroundWindow();
        if(!gate.ready(game,windowPid(fg),now))return;
        Candidate c{targets};
        EnumWindows(Candidate::visit,reinterpret_cast<LPARAM>(&c));
        if(!c.window){
            if(c.already)state=L"already";
            else failed(now);
            return;
        }
        if(IsIconic(c.window)){state=L"already";return;}
        if(fg==c.window||game==c.pid){state=L"skip";return;}
        record.pid=c.pid;record.start=c.start;
        record.tid=GetWindowThreadProcessId(c.window,nullptr);
        InterlockedExchangePointer(&record.handle,c.window);
        confirmed=activated=false;verified=0;
        if(!sameWindow(record)||GetForegroundWindow()!=fg||windowPid(fg)!=game||
           !IsWindowVisible(c.window)||!IsWindowEnabled(c.window)||IsIconic(c.window)||
           !ShowWindowAsync(c.window,SW_SHOWMINNOACTIVE)){
            InterlockedExchangePointer(&record.handle,nullptr);
            if(GetForegroundWindow()==c.window||IsIconic(c.window))state=L"skip";
            else failed(now);
        }else {issued=now;state=L"pending";}
    }
};
