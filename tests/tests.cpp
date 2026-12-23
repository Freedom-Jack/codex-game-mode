#include "../src/control.h"
static unsigned tests=0;
#define CHECK(x) do{ ++tests; if(!(x)){std::printf("FAIL line %d, error %lu: %s\n",__LINE__,GetLastError(),#x);std::fflush(stdout);return 1;} }while(0)
Handle spawn(const Str& path,const Str& flags,bool inherit=false,Handle* thread=nullptr){
    Str cmd=L"\""+path+L"\" "+flags;
    STARTUPINFOW si{};si.cb=sizeof(si);
    PROCESS_INFORMATION pi{};
    if(!CreateProcessW(path.c_str(),cmd.data(),nullptr,nullptr,inherit,CREATE_NO_WINDOW|NORMAL_PRIORITY_CLASS,
                       nullptr,nullptr,&si,&pi))return {};
    if(thread)thread->reset(pi.hThread);else CloseHandle(pi.hThread);
    return Handle(pi.hProcess);
}
struct Worker {
    SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
    Handle stop{CreateEventW(&sa,TRUE,FALSE,nullptr)},burn{CreateEventW(&sa,FALSE,FALSE,nullptr)},proc,thread;
    explicit Worker(const Str& exe){
        wchar_t args[120]{};
        StringCchPrintfW(args,ARRAYSIZE(args),L"--worker %p %p",stop.h,burn.h);
        proc=spawn(exe,args,true,&thread);
    }
    Target target()const{return {GetProcessId(proc.h),born(proc.h),Role::Tool};}
    ~Worker(){SetEvent(stop.h);if(proc)WaitForSingleObject(proc.h,3000);}
};
int worker(int argc,wchar_t** args){
    if(argc!=4)return 2;
    HANDLE stop=nullptr,burn=nullptr;
    if(swscanf_s(args[2],L"%p",&stop)!=1||swscanf_s(args[3],L"%p",&burn)!=1)return 2;
    HANDLE events[]={stop,burn};
    if(WaitForMultipleObjects(2,events,FALSE,90000)==WAIT_OBJECT_0+1){
        ULONGLONG end=GetTickCount64()+2900;
        volatile DWORD n=7;
        while(GetTickCount64()<end&&WaitForSingleObject(stop,0)==WAIT_TIMEOUT)
            for(int i=0;i<10000;++i)n=n*1664525u+1013904223u;
        WaitForSingleObject(stop,90000);
    }
    return 0;
}
int gamePolicy(){
    Config settings;
    CHECK(SettingsReader(LR"({"dynamicDetection":true,"logEnabled":false,"extraGames":[],"excludeTools":[],"cpuCapPercent":15})").parse(settings));
    CHECK(settings.minimize&&settings.shellCap==5);
    CHECK(SettingsReader(LR"({"dynamicDetection":true,"logEnabled":true,"extraGames":[],"excludeTools":[],"cpuCapPercent":15,"minimizeCodex":false,"powerShellCapPercent":0})").parse(settings));
    CHECK(!settings.minimize&&!settings.shellCap);
    CHECK(!SettingsReader(LR"({"dynamicDetection":true,"logEnabled":true,"extraGames":[],"excludeTools":[],"cpuCapPercent":15,"minimizeCodex":true,"powerShellCapPercent":1})").parse(settings));
    CHECK(!SettingsReader(LR"({"minimizeCodex":true,"logEnabled":true,"extraGames":[],"excludeTools":[],"cpuCapPercent":15})").parse(settings));
    FocusGate gate;
    CHECK(!gate.ready(0,0,100));
    CHECK(!gate.ready(1,2,1000));
    CHECK(!gate.ready(1,1,1100));
    CHECK(!gate.ready(1,1,2200));
    CHECK(!gate.ready(1,2,2400));
    CHECK(!gate.ready(1,1,4000));
    CHECK(gate.ready(1,1,5800));
    CHECK(!gate.ready(1,1,8000));
    CHECK(!gate.ready(1,2,10000)&&!gate.ready(1,1,12000));
    CHECK(powerShellImage(L"pwsh.exe")&&powerShellImage(L"powershell.exe"));
    CHECK(!powerShellImage(L"cmd.exe")&&!powerShellImage(L"bash.exe"));
    CHECK(childRole(Role::None,L"pwsh.exe")==Role::None);
    CHECK(childRole(Role::Desktop,L"pwsh.exe")==Role::None);
    CHECK(childRole(Role::Shell,L"pythonw.exe")==Role::None);
    CHECK(!sustained(1400000,5000000,true));
    CHECK(!sustained(1500000,18000000,true));
    CHECK(sustained(5000000,18000000,true));
    CHECK(shares(1500,500,0,0,1).shells==500);
    CHECK(shares(1500,500,1,0,1).tools==1000);
    CHECK(shares(1500,500,0,0,3).shells==166);
    CHECK(shares(1500,0,1,0,2).shells==0);
    bool bound=true;
    for(int r:{500,1500,8000})for(int limit:{0,200,500,4000})
        for(int a=0;a<=GROUPS;a++)for(int b=0;b<=GROUPS-a;b++)for(int p=0;p<=GROUPS-a-b;p++){
            const auto plan=shares(r,limit,a,b,p);
            bound&=plan.tools*a+plan.standby*b+plan.shells*p<=r&&plan.shells*p<=limit;
        }
    CHECK(bound);
    return 0;
}
int policy(){
    auto libs=steam::fields(LR"("libraryfolders" { "0" { "path" "C:\\Steam" "apps" { "path" "not-a-library" } } "1" { "path" "D:\\Games" } })",L"path",2);
    CHECK(libs.size()==2&&libs[0]==L"C:\\Steam"&&libs[1]==L"D:\\Games");
    CHECK(steam::fields(L"\"libraryfolders\" {",L"path",2).empty());
    CHECK(steam::installation(LR"("AppState" { "appid" "123" "installdir" "测试游戏" })")==L"测试游戏");
    CHECK(steam::installation(LR"("AppState" { "appid" "431960" "installdir" "Wallpaper" })").empty());
    CHECK(steam::installation(LR"("AppState" { "appid" "228980" "installdir" "Shared" })").empty());
    CHECK(steam::installation(LR"("AppState" { "appid" "23" "installdir" "..\\outside" })").empty());
    Names roots={L"D:\\steamapps\\common\\Puzzle\\"};
    CHECK(steam::inside(roots,L"d:\\SteamApps\\Common\\PUZZLE\\bin\\Play.exe"));
    CHECK(!steam::inside(roots,L"D:\\steamapps\\common\\Puzzle 2\\Play.exe"));
    CHECK(!steam::inside(roots,L"D:\\steamapps\\common\\Puzzle\\Sen3Launcher.exe"));
    CHECK(!steam::inside(roots,L"D:\\steamapps\\common\\Puzzle\\bin\\UnityCrashHandler64.exe"));
    CHECK(!steam::inside(roots,L"D:\\steamapps\\common\\Puzzle\\bin\\EasyAntiCheat.exe"));
    CHECK(!steam::inside(roots,L"D:\\steamapps\\common\\Puzzle\\bin\\ffmpeg.exe"));
    CHECK(!steam::inside(roots,L"D:\\steamapps\\common\\Puzzle\\App.dll"));
    Config c;c.dynamic=false;
    CHECK(SettingsReader(LR"({"dynamicDetection":false,"logEnabled":false,"extraGames":["Example.EXE"],"excludeTools":["rustc.exe"],"cpuCapPercent":15})").parse(c));
    CHECK(!c.log&&!c.dynamic&&c.cap==15&&contains(c.games,L"example.exe"));
    CHECK(!SettingsReader(LR"({"cpuCapPercent":-1})").parse(c));
    CHECK(!SettingsReader(LR"({"cpuCapPercent":90})").parse(c));
    CHECK(!SettingsReader(LR"({"extraGames":["*.exe"]})").parse(c));
    CHECK(!SettingsReader(LR"({"logEnabled":true,"logEnabled":false})").parse(c));
    CHECK(c.cap==15&&!c.log);
    Detector d;DWORD pid=GetCurrentProcessId();
    CHECK(d.detect({{pid,1,L"azurpromilia.exe"}},c)==L"蓝色星原");
    CHECK(d.detect({{pid,1,L"launcher.exe"}},c).empty());
    CHECK(d.detect({{pid,1,L"example.exe"}},c)==L"自定义游戏");
    CHECK(d.detect({{pid,7,L"client-win64-shipping.exe"},{7,1,L"wuthering waves.exe"}},c)==L"鸣潮");
    CHECK(d.detect({{pid,7,L"client-win64-shipping.exe"},{7,1,L"unknown.exe"}},c).empty());
    CHECK(wuIdentity(L"",L"f:\\kuro\\wuthering waves game\\client\\a.exe",L""));
    CHECK(engineClass(L"UnityWndClass")&&engineClass(L"UnrealWindow")&&!engineClass(L"Chrome_WidgetWin_1"));
    CHECK(coversMonitor({0,0,1920,1080},{0,0,1920,1080})&&!coversMonitor({0,0,1024,768},{0,0,1920,1080}));
    CHECK(rootRole(L"codex.exe",L"c:\\prod\\codex.exe")==Role::None);
    CHECK(rootRole(L"chatgpt.exe",L"c:\\windowsapps\\openai.codex_123\\app\\chatgpt.exe")==Role::Desktop);
    CHECK(childRole(Role::None,L"python.exe")==Role::None);
    CHECK(childRole(Role::Desktop,L"node.exe")==Role::None);
    CHECK(childRole(Role::Agent,L"pwsh.exe")==Role::Shell);
    CHECK(childRole(Role::Shell,L"python.exe")==Role::Tool);
    CHECK(childRole(Role::Shell,L"pythonw.exe")==Role::None);
    CHECK(childRole(Role::Shell,L"chrome.exe")==Role::None);
    CHECK(childRole(Role::Tool,L"rustc.exe")==Role::Tool);
    CHECK(childRole(Role::Agent,L"codex-windows-sandbox-service.exe")==Role::None);
    return 0;
}
Stamp used(HANDLE p){
    FILETIME a{},b{},u{},k{};GetProcessTimes(p,&a,&b,&u,&k);return ftime(k)+ftime(u);
}
int processes(const Str& exe){
    Worker first(exe);CHECK(first.proc);
    Target t=first.target();CHECK(t.start&&t.pid);
    std::unordered_map<DWORD,int> ids{{t.pid,1}};
    std::vector<ThreadRow> batch;
    CHECK(batchThreads(ids,batch));
    CHECK(!batch.empty()&&batch.front().pid==t.pid);
    Control c;CHECK(c.start(15));CHECK(c.healthy());CHECK(c.effectiveCap()==15);
    Target wrong=t;++wrong.start;
    CHECK(c.update({wrong}).skipped==1);
    CHECK(GetPriorityClass(first.proc.h)==NORMAL_PRIORITY_CLASS);
    auto s=c.update({t});
    std::printf("normal test: lowered=%u capped=%u fallback=%u\n",s.lowered,s.capped,s.limited);
    CHECK(s.lowered==1&&s.capped==1);
    CHECK(GetPriorityClass(first.proc.h)==NORMAL_PRIORITY_CLASS);
    CHECK(GetThreadPriority(first.thread.h)==THREAD_PRIORITY_LOWEST);
    Worker late(exe);CHECK(late.proc);
    Target a{GetCurrentProcessId(),born(GetCurrentProcess()),Role::Agent};
    Table table;CHECK(snapshot(table));
    auto sub=descendants(table,Config{},{a});
    CHECK(sub.size()==3);
    Config exclude;exclude.excluded.push_back(L"pytest.exe");
    CHECK(descendants(table,exclude,{a}).size()==1);
    auto fake=a;fake.start=late.target().start+1000;
    CHECK(descendants(table,Config{},{fake}).size()==1);
    s=c.update(sub);CHECK(s.lowered==2&&s.capped==2);
    CHECK(c.update(sub).lowered==2);
    CHECK(SetThreadPriority(late.thread.h,THREAD_PRIORITY_BELOW_NORMAL));
    CHECK(c.stop()==0);
    CHECK(GetPriorityClass(first.proc.h)==NORMAL_PRIORITY_CLASS);
    CHECK(GetThreadPriority(first.thread.h)==THREAD_PRIORITY_NORMAL);
    CHECK(GetThreadPriority(late.thread.h)==THREAD_PRIORITY_BELOW_NORMAL);
    CHECK(c.start(0));CHECK(c.update({t}).capped==0);CHECK(c.stop()==0);
    CHECK(c.start(15));CHECK(c.update({t}).capped==1);CHECK(c.stop()==0);
    CHECK(GetPriorityClass(first.proc.h)==NORMAL_PRIORITY_CLASS);
    return 0;
}
int capTest(const Str& exe){
    Worker w(exe);CHECK(w.proc);Control c;
    // Use 1% only in this isolated test. No game or production process is used.
    CHECK(c.start(1));CHECK(c.update({w.target()}).capped==1);
    auto cpu=used(w.proc.h),time=GetTickCount64();
    SetEvent(w.burn.h);Sleep(2400);
    double avg=double(used(w.proc.h)-cpu)/10000.0/double(GetTickCount64()-time)*100.0/GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    std::printf("single synthetic worker, 1%% cap: %.2f%% of CPU\n",avg);
    CHECK(avg>0&&avg<2.5);
    CHECK(c.stop()==0);
    return 0;
}
int reusedSlots(const Str& exe){
    Control c;CHECK(c.start(15));
    for(int n=0;n<3;n++){
        Worker w(exe);CHECK(w.proc);
        auto t=w.target();
        CHECK(c.update({t}).capped==1);
    }
    CHECK(c.update({}).capped==0);
    Worker quiet(exe);CHECK(quiet.proc);
    auto t=quiet.target();t.metered=true;
    Sleep(400);
    auto stats=c.update({t});CHECK(stats.lowered==1);
    CHECK(c.stop()==0);
    CHECK(GetThreadPriority(quiet.thread.h)==THREAD_PRIORITY_NORMAL);
    return 0;
}
int shellPolicy(const Str& exe){
    Worker ps(exe),compiler(exe);
    CHECK(ps.proc&&compiler.proc);
    auto t=ps.target();t.role=Role::Shell;t.powerShell=true;
    Control c;CHECK(c.start(15,5));
    Stats state=c.update({t,compiler.target()});
    CHECK(state.shells==0&&state.capped==1);
    CHECK(c.stop()==0);
    CHECK(c.start(15,0));
    CHECK(c.update({t}).capped==0);
    CHECK(c.stop()==0);
    CHECK(c.start(15,5));
    SetEvent(ps.burn.h);
    Sleep(430);
    state=c.update({t,compiler.target()});
    for(int j=0;j<8&&!state.shells;j++){
        Sleep(230);state=c.update({t,compiler.target()});
    }
    CHECK(state.shells==1&&state.capped==2&&state.groups==2&&state.shellBudget==500);
    CHECK(GetPriorityClass(ps.proc.h)==NORMAL_PRIORITY_CLASS);
    CHECK(c.stop()==0);
    CHECK(GetThreadPriority(ps.thread.h)==THREAD_PRIORITY_NORMAL);
    SetEvent(ps.stop.h);
    return 0;
}
int crashTest(const Str& exe){
    Worker w(exe);CHECK(w.proc);
    auto t=w.target();
    auto simulated=spawn(selfPath(),L"--abandon "+std::to_wstring(t.pid)+L" "+std::to_wstring(t.start));
    CHECK(simulated);CHECK(WaitForSingleObject(simulated.h,12000)==WAIT_OBJECT_0);
    DWORD code=0;CHECK(GetExitCodeProcess(simulated.h,&code)&&code==77);
    for(int i=0;i<100&&GetThreadPriority(w.thread.h)!=THREAD_PRIORITY_NORMAL;i++)Sleep(50);
    CHECK(GetThreadPriority(w.thread.h)==THREAD_PRIORITY_NORMAL);
    return 0;
}
int wmain(int argc,wchar_t** argv){
    if(argc>1){
        Str op=argv[1];
        if(op==L"--guard")return guardMain(wcsstr(GetCommandLineW(),L"--guard "));
        if(op==L"--worker")return worker(argc,argv);
        if(op==L"--abandon"&&argc==4){
            Control c;Target t{wcstoul(argv[2],nullptr,10),_wcstoui64(argv[3],nullptr,10),Role::Tool};
            if(!c.start(15)||c.update({t}).lowered!=1)return 5;
            ExitProcess(77); // Deliberately skip local destructors in the test controller.
        }
        return 2;
    }
    if(policy()||gamePolicy())return 1;
    Str dir=folder()+L"\\fixture-"+std::to_wstring(GetCurrentProcessId());
    CHECK(CreateDirectoryW(dir.c_str(),nullptr));
    Str exe=dir+L"\\pytest.exe";CHECK(CopyFileW(selfPath().c_str(),exe.c_str(),TRUE));
    int rc=processes(exe)||capTest(exe)||crashTest(exe)||reusedSlots(exe)||shellPolicy(exe);
    DeleteFileW(exe.c_str());RemoveDirectoryW(dir.c_str());
    if(!rc)std::printf("PASS: %u checks\n",tests);
    return rc;
}
