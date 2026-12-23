#include "control.h"
#include "watch.h"
#include "tray.h"

namespace {
constexpr wchar_t CLASS_NAME[]=L"CodexGameMode.Tray.1";
constexpr wchar_t TITLE[]=L"Codex 游戏模式";
constexpr UINT TRAY_MSG=WM_APP+1, CONTROL=WM_APP+2;
constexpr UINT_PTR TIMER=1, FOCUS=2;
enum Cmd:UINT {Auto=101,Force,Off,Soft,Info,Reload,StartLogin,Exit,Edit,Minimize,Shell};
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
    Str reason,previous;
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
        const Str state=active?L"已让行 · "+reason:mode==Off?L"已暂停":failed?L"未能启动保护":L"自动待命";
        const Str detail=active?(L"\n降优先级 "+std::to_wstring(stats.lowered)+L" 个  ·  限速 "+std::to_wstring(stats.capped)+L" 个"):L"";
        tray.update(warn||mode==Off?2:active?1:0,Str(TITLE)+L" | "+state+detail+(warn?L"\n部分功能受限，双击查看":L""));
        wchar_t status[768]{};
        StringCchPrintfW(status,ARRAYSIZE(status),
            L"mode=%s active=%d game=%s lowered=%u limited=%u cap=%d denied=%u fallback=%u configError=%d guardError=%d restoreErrors=%u tray=%d threads=%u groups=%u jobError=%lu minimized=%d autoMin=%d psCount=%u psBudget100=%u psMax=%d maxCap=%d load=%d pressure=%d heavy=%u lead=%d fastMs=%u adaptive=%d stagger=%d mem=%d availMiB=%u win=%s tries=%u openFail=%u assignFail=%u fullFail=%u focus=%u peers=%u lead100=%u ioBusy=%u",
            mode==Off?L"off":mode==Force?L"on":L"auto",int(active),reason.empty()?L"-":reason.c_str(),
            stats.lowered,stats.capped,controller.effectiveCap(),stats.skipped,stats.limited,int(invalid),int(failed),restoreErrors,int(tray.shown),stats.threads,stats.groups,stats.error,
            int(controller.minimized()),int(autoMin()),stats.shells,stats.shellBudget,shellCap(),
            cap(),stats.load,stats.level,stats.heavy,stats.lead,active?watch.period():0u,int(cfg.adaptive),int(cfg.stagger),
            stats.memLevel,stats.avail,win(),controller.attempts(),stats.openFail,stats.assignFail,stats.full,
            stats.focus,stats.peers,stats.lead100,stats.ioBusy);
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
            reason=mode==Off?L"":mode==Force?L"手动":detector.detect(t,cfg);
            if(controller.active()&&(reason.empty()||!controller.healthy()))release();
            failed=false;
            if(!reason.empty()){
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
        Str s=controller.active()?L"正在为 "+reason+L" 让行":mode==Off?L"已暂停，后台按正常速度运行。":L"自动待命，等待游戏启动。";
        if(failed)s=L"恢复保护未就绪，已跳过限速。";
        if(invalid)s+=L"\n设置文件无效，请修正后重新加载。";
        s+=L"\n\n降低调度优先级　"+std::to_wstring(stats.lowered)+L" 个进程中的 "+std::to_wstring(stats.threads)+L" 个线程";
        s+=L"\n受 CPU 上限约束　"+std::to_wstring(stats.capped)+L" 个开发进程";
        s+=L"\n开发任务最高预算　"+(cap()?std::to_wstring(cap())+L"%":Str(L"关闭"));
        if(controller.effectiveCap()){
            s+=L"\n当前 CPU 预算　"+std::to_wstring(controller.effectiveCap())+L"%";
            s+=cfg.adaptive?L"（自动）":L"（固定）";
            s+=L"\n重负载组　"+std::to_wstring(stats.heavy);
            s+=stats.lead>=0?L"（轮流优先）":L"";
        }
        if(stats.memLevel||stats.avail){
            s+=L"\n可用内存　"+std::to_wstring(stats.avail)+L" MiB";
            s+=stats.memLevel==2?L"（紧张）":stats.memLevel?L"（偏低）":L"";
            if(stats.focus)s+=L"\n内存错峰　1 组优先，另 "+std::to_wstring(stats.peers)+L" 组保留运行额度";
        }
        wchar_t shellInfo[180]{};
        StringCchPrintfW(shellInfo,ARRAYSIZE(shellInfo),
            L"\n其中 PowerShell　%u 个，当前合计配额 %u.%02u%%\n自动最小化　%s",
            stats.shells,stats.shellBudget/100,stats.shellBudget%100,
            controller.minimized()?L"窗口已收起":eq(win(),L"reopened")?L"已手动展开":
            eq(win(),L"already")?L"原先已收起":eq(win(),L"retry")?L"等待重试":
            eq(win(),L"failed")?L"本轮未成功":autoMin()&&mode==Auto?L"启用":L"关闭");
        s+=shellInfo;
        if(controller.active()&&cap()&&!controller.effectiveCap())s+=L"\n系统不支持当前限制，已退回优先级模式。";
        if(stats.limited)s+=L"\n无法加入限速组　"+std::to_wstring(stats.limited);
        if(stats.limited)s+=L"（打开失败 "+std::to_wstring(stats.openFail)+L"，入组失败 "+
            std::to_wstring(stats.assignFail)+L"，无空组 "+std::to_wstring(stats.full)+L"）";
        if(stats.skipped)s+=L"\n无权限或已退出　"+std::to_wstring(stats.skipped);
        if(restoreErrors)s+=L"\n未确认恢复　"+std::to_wstring(restoreErrors);
        s+=L"\n\n内置游戏　鸣潮、蓝色星原\nSteam 游戏库及全屏 Unity / Unreal 识别　";
        s+=cfg.dynamic?L"开启":L"关闭";
        s+=L"\n不改变模型、推理强度和测试命令。";
        MessageBoxW(window,s.c_str(),TITLE,MB_OK|MB_ICONINFORMATION);
    }
    void execute(UINT id){
        if(busy)return;
        switch(id){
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
            if(startupState(true)<0)MessageBoxW(window,L"不能更改启动快捷方式。已有同名文件或目录不可写。",TITLE,MB_OK|MB_ICONWARNING);
            return;
        case Edit:{
            Str f=L"\""+folder()+L"\\config.json\"";
            wchar_t sys[MAX_PATH]{};GetSystemDirectoryW(sys,MAX_PATH);
            ShellExecuteW(window,L"open",(Str(sys)+L"\\notepad.exe").c_str(),f.c_str(),nullptr,SW_SHOWNORMAL);
            return;
        }
        case Exit:DestroyWindow(window);return;
        default:return;
        }
        tick();
    }
    void menu(){
        HMENU m=CreatePopupMenu();if(!m)return;
        auto add=[&](UINT cmd,const wchar_t* label,UINT flags=0){AppendMenuW(m,MF_STRING|flags,cmd,label);};
        auto split=[&](){AppendMenuW(m,MF_SEPARATOR,0,nullptr);};
        add(Info,L"查看运行状态");SetMenuDefaultItem(m,Info,FALSE);
        split();add(Auto,L"自动识别游戏");add(Force,L"始终为游戏让行");add(Off,L"暂停并恢复原速");
        CheckMenuRadioItem(m,Auto,Off,mode,MF_BYCOMMAND);
        split();
        add(Minimize,L"游戏在前台时最小化 Codex",(autoMin()?MF_CHECKED:0)|(!cfg.minimize||mode!=Auto?MF_GRAYED:0));
        add(Shell,L"限制高负载 PowerShell",(shellCap()?MF_CHECKED:0)|(!cfg.shellCap||!cap()?MF_GRAYED:0));
        add(Soft,L"仅降低优先级（本次运行）",(soft||!cfg.cap?MF_CHECKED:0)|(!cfg.cap?MF_GRAYED:0));
        int login=startupState();
        add(StartLogin,L"登录 Windows 时启动",login>0?MF_CHECKED:login<0?MF_GRAYED:0);
        add(Edit,L"编辑设置…");add(Reload,L"重新加载设置");
        split();add(Exit,L"退出并恢复原速");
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
        output(L"game="+d.detect(t,c)+L" targets="+std::to_wstring(classify(t,c).size()));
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
