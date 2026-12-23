#include "control.h"
#include "watch.h"
#include "tray.h"
#include "ui.h"

namespace {
constexpr wchar_t CLASS_NAME[]=L"CodexGameMode.Tray.1";
constexpr UINT TRAY_MSG=WM_APP+1, CONTROL=WM_APP+2;
constexpr UINT_PTR TIMER=1, FOCUS=2;
UINT taskbarRestart=0;
HWND window=nullptr;
struct App {
    Config cfg;
    Detector detector;
    Tray tray;
    Control controller;
    Watch watch;
    ULONGLONG nextFull=0,lastWarning=0;
    std::vector<Target> watched;
    bool priorWarn=false;
    UINT mode=Auto;
    bool soft=false,invalid=false,busy=false,failed=false,noMini=false,noShell=false;
    unsigned restoreErrors=0;
    Stats stats;
    Game reason=Game::None;
    Language ui;
    Str previous;
    StatusView view()const{
        return {ui,stats,reason,mode,controller.active(),failed,invalid,restoreErrors};
    }
    int cap()const{return soft?0:cfg.cap;}
    bool autoMin()const{return cfg.minimize&&!noMini;}
    int shellCap()const{return noShell?0:std::min(cfg.shellCap,cap());}
    void release(){
        if(controller.active()){
            restoreErrors=controller.stop();
            logLine(cfg,L"restore errors="+std::to_wstring(restoreErrors));
        }
        stats={};nextFull=0;watch=Watch{};watched.clear();
    }
    const wchar_t* win()const{
        return autoMin()&&mode==Auto?controller.windowState():L"off";
    }
    void refresh(){
        const bool active=controller.active();
        const bool warn=failed||invalid||restoreErrors||stats.skipped||stats.limited||(active&&cap()&&!controller.effectiveCap());
        const auto presentation=view();
        const Str state=presentation.state();
        tray.update(warn||mode==Off?2:active?1:0,presentation.tip(state,warn));
        wchar_t status[768]{};
        StringCchPrintfW(status,ARRAYSIZE(status),
            L"mode=%s active=%d game=%s lowered=%u limited=%u cap=%d denied=%u fallback=%u configError=%d guardError=%d restoreErrors=%u tray=%d threads=%u groups=%u jobError=%lu minimized=%d autoMin=%d psCount=%u psBudget100=%u psMax=%d maxCap=%d load=%d pressure=%d heavy=%u lead=%d fastMs=%u adaptive=%d stagger=%d mem=%d availMiB=%u win=%s tries=%u openFail=%u assignFail=%u fullFail=%u focus=%u peers=%u lead100=%u ioBusy=%u lang=%s",
            mode==Off?L"off":mode==Force?L"on":L"auto",int(active),reason==Game::None?L"-":ui.token(reason),
            stats.lowered,stats.capped,controller.effectiveCap(),stats.skipped,stats.limited,int(invalid),int(failed),restoreErrors,int(tray.shown),stats.threads,stats.groups,stats.error,
            int(controller.minimized()),int(autoMin()),stats.shells,stats.shellBudget,shellCap(),
            cap(),stats.load,stats.level,stats.heavy,stats.lead,active?watch.period():0u,int(cfg.adaptive),int(cfg.stagger),
            stats.memLevel,stats.avail,win(),controller.attempts(),stats.openFail,stats.assignFail,stats.full,
            stats.focus,stats.peers,stats.lead100,stats.ioBusy,ui.code());
        SetWindowTextW(window,status);
        Str key=state+L"/"+std::to_wstring(cap())+L"/"+win();
        auto now=GetTickCount64();
        if(key!=previous||(warn!=priorWarn&&(!lastWarning||now-lastWarning>=15000))){
            logLine(cfg,status);previous=key;
            if(warn!=priorWarn)lastWarning=now;
            priorWarn=warn;
        }
    }
    void tick(bool periodic=false){
        if(busy)return;
        busy=true;
        const auto now=GetTickCount64();
        Table t;
        bool fast=periodic&&controller.healthy()&&now<nextFull&&!watch.changed(cfg,&t);
        bool good=fast||mode==Off||!t.empty()||
            (controller.active()?watch.full(cfg,t):snapshot(t));
        if(fast){
            controller.updateWindow(watched,detector.gameId,autoMin()&&mode==Auto);
            stats=controller.update({},false);
        }else if(good){
            nextFull=now+1800;
            reason=mode==Off?Game::None:mode==Force?Game::Manual:detector.detect(t,cfg);
            if(controller.active()&&(reason==Game::None||!controller.healthy()))release();
            failed=false;
            if(reason!=Game::None){
                if(controller.active()||controller.start(cap(),shellCap(),cfg.adaptive,cfg.stagger,cfg.memory,cfg.memoryStagger)){
                    watched=classify(t,cfg);
                    watch.reset(watched,&t);
                    controller.updateWindow(watched,detector.gameId,autoMin()&&mode==Auto);
                    stats=controller.update(watched);
                }else failed=true;
            }
        }
        refresh();
        busy=false;
        KillTimer(window,TIMER);
        if(mode!=Off||!tray.shown)SetTimer(window,TIMER,failed?15000:controller.active()?Watch::interval:!good||!tray.shown?4000:15000,nullptr);
    }
    void report(){
        ui.message(window,view().report(cfg,cap(),controller.effectiveCap(),win(),controller.minimized()),MB_ICONINFORMATION);
    }
    void language(UINT id){
        ui.select(id,GetUserDefaultUILanguage());
        refresh();
        if(!ui.save(Language::path()))
            ui.message(window,ui.text(L"Language changed for this session. Could not save CodexGameMode.ini.",
                                     L"语言已切换。无法保存 CodexGameMode.ini，本次选择仅在当前运行期间有效。"),MB_ICONWARNING);
    }
    void execute(UINT id){
        if(busy)return;
        switch(id){
        case LangSystem:case LangEnglish:case LangChinese:language(id);return;
        case Auto:case Force:case Off:mode=id;break;
        case Soft:release();soft=!soft;break;
        case Minimize:noMini=!noMini;break;
        case Shell:release();noShell=!noShell;break;
        case Reload:{
            Config next;
            invalid=!loadSettings(next);
            if(!invalid){release();controller.discardJobs();cfg=std::move(next);soft=noMini=noShell=false;detector=Detector{};}
            break;
        }
        case Info:report();return;
        case StartLogin:
            if(startupState(true)<0)ui.message(window,
                ui.text(L"Cannot update startup. Check the shortcut name and write permissions.",
                        L"不能更改启动快捷方式。已有同名文件或目录不可写。"),MB_ICONWARNING);
            return;
        case Edit:{
            Str f=L"\""+folder()+L"\\config.json\"";
            wchar_t sys[MAX_PATH]{};GetSystemDirectoryW(sys,MAX_PATH);
            auto result=ShellExecuteW(window,L"open",(Str(sys)+L"\\notepad.exe").c_str(),f.c_str(),nullptr,SW_SHOWNORMAL);
            if(reinterpret_cast<INT_PTR>(result)<=32)ui.message(window,
                ui.text(L"Could not open config.json in Notepad.",L"无法用记事本打开 config.json。"),MB_ICONWARNING);
            return;
        }
        case Exit:DestroyWindow(window);return;
        default:return;
        }
        tick();
    }
    void menu(){
        HMENU m=ui.menu(mode,cfg,autoMin(),shellCap()!=0,soft,startupState());
        if(!m)return;
        POINT pt{};GetCursorPos(&pt);SetForegroundWindow(window);
        UINT id=TrackPopupMenu(m,TPM_RETURNCMD|TPM_RIGHTBUTTON,pt.x,pt.y,0,window,nullptr);
        DestroyMenu(m);PostMessageW(window,WM_NULL,0,0);execute(id);
    }
} app;
void CALLBACK onFocus(HWINEVENTHOOK,DWORD,HWND fg,LONG,LONG,DWORD,DWORD){
    if(window&&app.mode==Auto&&app.controller.active())app.controller.onForeground(fg);
    if(window&&app.mode==Auto&&!app.controller.active())SetTimer(window,FOCUS,500,nullptr);
}
LRESULT CALLBACK procedure(HWND h,UINT m,WPARAM w,LPARAM l){
    if(m==taskbarRestart&&taskbarRestart!=0){app.tray.shown=false;app.tick();return 0;}
    switch(m){
    case TRAY_MSG:
        if(l==WM_RBUTTONUP)app.menu();
        if(l==WM_LBUTTONDBLCLK)app.report();
        return 0;
    case CONTROL:
        if(w==Auto||w==Off||w==Force||w==Exit||w==Reload)app.execute(UINT(w));
        return 0;
    case WM_SETTINGCHANGE:
        if(app.ui.choice==LangSystem){
            const bool old=app.ui.chinese;
            app.ui.select(LangSystem,GetUserDefaultUILanguage());
            if(old!=app.ui.chinese)app.refresh();
        }
        return 0;
    case WM_TIMER:
        if(w==FOCUS)KillTimer(h,FOCUS);
        app.tick(w==TIMER);return 0;
    case WM_QUERYENDSESSION:return TRUE;
    case WM_ENDSESSION:if(w)app.release();return 0;
    case WM_DESTROY:app.release();app.tray.clear();PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(h,m,w,l);
}
void output(const Str& s){writeBytes(GetStdHandle(STD_OUTPUT_HANDLE),utf8(s+L"\r\n"));}
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR args,int){
    Str cmd=args;
    if(cmd.rfind(L"--guard ",0)==0)return guardMain(args);
    if(cmd==L"--steam-check"){
        steam::Catalog c;c.scan(steam::home());
        output(L"steamDirectories="+std::to_wstring(c.roots.size()));
        return 0;
    }
    if(cmd==L"--probe"){
        Table t;Config c;Detector d;
        if(!loadSettings(c)||!snapshot(t))return 2;
        Language ui;ui.load();
        output(Str(L"game=")+ui.token(d.detect(t,c))+L" targets="+std::to_wstring(classify(t,c).size()));
        return 0;
    }
    HWND old=FindWindowW(CLASS_NAME,nullptr);
    if(cmd==L"--status"){
        if(!old){output(L"not-running");return 2;}
        wchar_t buf[768]{};GetWindowTextW(old,buf,ARRAYSIZE(buf));output(buf);return 0;
    }
    UINT requested=cmd==L"--auto"?Auto:cmd==L"--on"?Force:cmd==L"--off"?Off:cmd==L"--exit"?Exit:cmd==L"--reload"?Reload:0;
    if(!cmd.empty()&&!requested)return 1;
    if(old){
        if(requested&&!SendMessageTimeoutW(old,CONTROL,requested,0,SMTO_ABORTIFHUNG|SMTO_BLOCK,9000,nullptr))return 3;
        return 0;
    }
    if(requested==Exit||requested==Reload)return 2;
    Handle singleton(CreateMutexW(nullptr,FALSE,L"Local\\CodexGameMode.1"));
    if(!singleton||GetLastError()==ERROR_ALREADY_EXISTS)return 1;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    HRESULT init=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED|COINIT_DISABLE_OLE1DDE);
    WNDCLASSW wc{};wc.hInstance=instance;wc.lpfnWndProc=procedure;wc.lpszClassName=CLASS_NAME;
    if(!RegisterClassW(&wc))return 3;
    window=CreateWindowExW(WS_EX_TOOLWINDOW,CLASS_NAME,L"",WS_POPUP,0,0,0,0,nullptr,nullptr,instance,nullptr);
    if(!window)return 3;
    taskbarRestart=RegisterWindowMessageW(L"TaskbarCreated");
    app.tray.init(window,TRAY_MSG);
    app.ui.load();
    app.invalid=!loadSettings(app.cfg);
    app.mode=app.invalid?Off:requested?requested:Auto;
    auto hook=SetWinEventHook(EVENT_SYSTEM_FOREGROUND,EVENT_SYSTEM_FOREGROUND,nullptr,onFocus,0,0,
                              WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);
    app.tick();
    MSG m{};
    while(GetMessageW(&m,nullptr,0,0)>0){TranslateMessage(&m);DispatchMessageW(&m);}
    if(hook)UnhookWinEvent(hook);
    app.release();if(SUCCEEDED(init))CoUninitialize();
    return 0;
}
