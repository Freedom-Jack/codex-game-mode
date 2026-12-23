#include "../src/base.h"
// Hold only the memory reading constant in isolated controller tests.
// No test switch, process injection or artificial RAM load in the tray app.
static bool lowMemoryFixture=false;
static BOOL testMemoryReading(LPMEMORYSTATUSEX m){
    if(!lowMemoryFixture)return GlobalMemoryStatusEx(m);
    m->ullTotalPhys=16ULL<<30;m->ullAvailPhys=1ULL<<30;return TRUE;
}
#define GlobalMemoryStatusEx testMemoryReading
#include "../src/control.h"
#undef GlobalMemoryStatusEx
#include "../src/watch.h"
#include "../src/ui.h"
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
int policyV14(){
    Config cfg;
    CHECK(SettingsReader(LR"({"dynamicDetection":true,"logEnabled":false,"extraGames":[],"excludeTools":[],"cpuCapPercent":15})").parse(cfg));
    CHECK(cfg.memoryStagger);
    CHECK(SettingsReader(LR"({"dynamicDetection":true,"logEnabled":false,"extraGames":[],"excludeTools":[],"cpuCapPercent":15,"memoryStagger":false})").parse(cfg));
    CHECK(!cfg.memoryStagger);
    CHECK(!SettingsReader(LR"({"dynamicDetection":true,"logEnabled":false,"extraGames":[],"excludeTools":[],"cpuCapPercent":15,"memoryStagger":0})").parse(cfg));
    JobDemand d;
    constexpr ULONGLONG mb=1ULL<<20;
    d.observe(100*mb,0,1000);CHECK(!d.ioUntil);
    d.observe(107*mb,0,2000);CHECK(!d.ioUntil);
    d.observe(115*mb,0,3000);CHECK(d.ioUntil==4800);
    d.observe(115*mb,16*mb,5000);CHECK(d.ioUntil==6800);
    d.observe(0,0,6000);CHECK(!d.ioUntil);
    d.observe(500*mb,0,10000);CHECK(!d.ioUntil);
    CHECK(Rotation::window(2,2)==4500&&Rotation::window(1,2)==3600);
    CHECK(Rotation::window(2,GROUPS)==900);
    bool sh[GROUPS]{},busy[GROUPS]={true,true,true};
    for(int level:{0,1,2}){
        Rotation r;
        int amounts[GROUPS]={166,166,166};
        r.distribute(amounts,busy,sh,500,1000,true,level);
        CHECK(r.lead==0&&amounts[1]==(level==2?21:level==1?56:83)&&amounts[2]==amounts[1]);
        CHECK(amounts[0]+amounts[1]+amounts[2]==498);
    }
    Rotation r;
    int a[GROUPS]={250,250};
    r.distribute(a,busy,sh,500,1000,true,2);CHECK(a[0]==218+250&&a[1]==32);
    int b[GROUPS]={250,250};
    r.distribute(b,busy,sh,500,5499,true,2);CHECK(r.lead==0);
    int c[GROUPS]={250,250};
    r.distribute(c,busy,sh,500,5500,true,2);CHECK(r.lead==1&&c[0]==32);
    int e[GROUPS]={250,0,250};
    r.distribute(e,busy,sh,500,5600,true,2);CHECK(r.lead==2&&e[1]==0);
    int alone[GROUPS]={500};
    r.distribute(alone,busy,sh,500,5700,true,2);CHECK(r.lead==-1&&alone[0]==500);
    bool sound=true;
    for(int level:{1,2})for(int total:{500,800})for(int ps:{200,300,500})
    for(int n=2;n<=GROUPS;++n)for(int shells=0;shells<=n;++shells)
    for(int wait=0;wait<=GROUPS-n;++wait){
        auto fair=shares(total,ps,n-shells,wait,shells);
        Rotation rot;
        auto step=Rotation::window(level,n);
        sound&=step*n<=14400;
        for(int j=0;j<n*2;++j){
            bool h[GROUPS]{},shell[GROUPS]{};int amt[GROUPS]{},before=0;
            for(int i=0;i<n+wait;++i){
                h[i]=i<n;shell[i]=i<shells;
                amt[i]=shell[i]?fair.shells:h[i]?fair.tools:fair.standby;
                before+=amt[i];
            }
            rot.distribute(amt,h,shell,ps,1000+j*step,true,level);
            int sum=0,ss=0;
            for(int i=0;i<n+wait;++i){
                sound&=amt[i]>0;
                if(i>=n)sound&=amt[i]==fair.standby;
                sum+=amt[i];if(shell[i])ss+=amt[i];
            }
            sound&=sum==before&&sum<=total&&ss<=ps&&rot.lead==j%n;
        }
    }
    CHECK(sound);
    return 0;
}
int policyV13(){
    Config settings;
    CHECK(settings.memory);
    CHECK(SettingsReader(LR"({"dynamicDetection":true,"logEnabled":false,"extraGames":[],"excludeTools":[],"cpuCapPercent":15,"adaptiveBudget":true,"staggerHeavyTasks":true,"memoryAware":false})").parse(settings));
    CHECK(!settings.memory);
    CHECK(!SettingsReader(LR"({"dynamicDetection":true,"logEnabled":false,"extraGames":[],"excludeTools":[],"cpuCapPercent":15,"memoryAware":1})").parse(settings));
    MemoryPressure m;
    m.observe(16200,1000,1000);CHECK(m.level==0);
    m.observe(16200,1000,1150);CHECK(m.level==0);
    m.observe(16200,2000,2000);CHECK(m.level==0);
    m.observe(16200,1400,3000);m.observe(16200,1300,4000);
    CHECK(m.level==1&&m.limit(15)==8&&m.limit(5)==5);
    m.observe(16200,1030,5000);m.observe(16200,1010,6000);
    CHECK(m.level==2&&m.limit(15)==5&&m.limit(0)==0);
    m.observe(16200,1340,7000);m.observe(16200,1450,8000);
    m.observe(16200,1500,12000);CHECK(m.level==2);
    m.observe(16200,1500,13000);CHECK(m.level==1);
    m.observe(16200,1820,14000);m.observe(16200,1800,19000);CHECK(m.level==0);
    m.observe(16200,420,20000);m.observe(16200,420,21000);CHECK(m.level==2);
    m.observe(16200,410,31000);CHECK(m.level==0);
    m.observe(0,0,32000);CHECK(m.level==0&&m.available==0);
    m.observe(65000,2700,33000);m.observe(65000,2700,34000);CHECK(m.level==0);
    Rotation rotation;
    bool hot[GROUPS]={true,true},ps[GROUPS]{};
    for(ULONGLONG now:{1000ULL,3150ULL,4000ULL}){
        int a[GROUPS]={250,250};
        rotation.distribute(a,hot,ps,500,now,true);
        CHECK(rotation.lead==(now==4000?1:0)&&a[0]+a[1]==500&&a[0]&&a[1]);
    }
    Admission a;
    for(unsigned i=0;i<9;i++){
        auto now=a.next;
        a.failed(Miss::Open,ERROR_ACCESS_DENIED,now);
        CHECK(a.next-now==std::min(1800u<<i,28800u));
        CHECK(!a.due(a.next-1,true)&&a.due(a.next,false));
    }
    a.failed(Miss::Full,ERROR_ACCESS_DENIED,53000);
    CHECK(a.due(53001,true)&&!a.due(53001,false));
    a.failed(Miss::Assign,ERROR_ACCESS_DENIED,62000);CHECK(!a.due(62001,true));
    FocusGate g;
    CHECK(!g.ready(2,2,1000));CHECK(g.ready(2,2,2600));
    g.failure(2600);CHECK(!g.ready(2,2,4399));CHECK(g.ready(2,2,4400));
    g.failure(4400);CHECK(!g.ready(2,2,7999));CHECK(g.ready(2,2,8001));
    g.failure(8001);CHECK(!g.ready(2,2,99999)&&g.tried&&g.attempts==3);
    CHECK(childRole(Role::None,L"pwsh.exe")==Role::None);
    CHECK(childRole(Role::None,L"pytest.exe")==Role::None);
    CHECK(childRole(Role::Shell,L"pythonw.exe")==Role::None);
    CHECK(childRole(Role::Helper,L"python.exe")==Role::None);
    return 0;
}
int policyV12(){
    Config cfg;
    CHECK(cfg.adaptive&&cfg.stagger);
    CHECK(SettingsReader(LR"({"dynamicDetection":true,"logEnabled":true,"extraGames":[],"excludeTools":[],"cpuCapPercent":8,"adaptiveBudget":false,"staggerHeavyTasks":false})").parse(cfg));
    CHECK(!cfg.adaptive&&!cfg.stagger&&cfg.cap==8);
    CHECK(!SettingsReader(LR"({"dynamicDetection":true,"logEnabled":true,"extraGames":[],"excludeTools":[],"cpuCapPercent":8,"adaptiveBudget":"yes"})").parse(cfg));
    Pressure p;
    CHECK(p.budget(15,1)==15&&p.budget(15,2)==8);
    p.observe(99,300);p.observe(78,600);CHECK(p.level==0);
    p.observe(81,900);p.observe(83,1200);
    CHECK(p.level==1&&p.budget(15,0)==8&&p.budget(6,3)==6);
    p.observe(96,1500);p.observe(94,1800);
    CHECK(p.level==2&&p.budget(15,0)==5&&p.budget(0,0)==0);
    p.observe(63,2100);p.observe(64,5400);CHECK(p.level==2);
    p.observe(89,5700);p.observe(67,6000);CHECK(p.level==2);
    p.observe(61,9600);CHECK(p.level==1);
    p.observe(66,9900);p.observe(61,13500);CHECK(p.level==0);
    Rotation r;
    bool all[GROUPS]={true,true,true},shell[GROUPS]{};
    for(int j=0;j<6;j++){
        int a[GROUPS]={266,266,266};
        r.distribute(a,all,shell,500,1000+2100*j);
        CHECK(r.lead==j%3&&a[r.lead]==532);
        CHECK(a[0]+a[1]+a[2]==798&&a[(r.lead+1)%3]==133);
    }
    int one[GROUPS]={500};bool solo[GROUPS]={true};
    r.distribute(one,solo,shell,500,16000);
    CHECK(r.lead==-1&&one[0]==500);
    bool sound=true;
    for(int c:{500,800,1500})for(int ps:{200,500})for(int n=2;n<=GROUPS;++n)
        for(int m=0;m<=n;++m)for(int wait=0;wait<=GROUPS-n;++wait){
            auto fair=shares(c,ps,n-m,wait,m);
            Rotation rot;
            for(int j=0;j<n;j++){
                bool hot[GROUPS]{},sh[GROUPS]{};int a[GROUPS]{};
                int old=0;
                for(int i=0;i<n+wait;i++){
                    hot[i]=i<n;sh[i]=i<m;
                    a[i]=sh[i]?fair.shells:hot[i]?fair.tools:fair.standby;
                    old+=a[i];
                }
                rot.distribute(a,hot,sh,ps,1000+2100*j);
                int sum=0,shells=0;
                for(int i=0;i<n+wait;i++){
                    sum+=a[i];if(sh[i])shells+=a[i];
                    sound&=a[i]>0;
                }
                sound&=sum==old&&sum<=c&&shells<=ps&&rot.lead==j;
            }
        }
    CHECK(sound);
    return 0;
}
int watchTest(const Str& exe){
    Watch w;Config cfg;
    Worker a(exe);CHECK(a.proc);
    Target parent{GetCurrentProcessId(),born(GetCurrentProcess()),Role::Agent};
    w.reset({parent});
    bool found=false;
    for(int n=0;n<3&&!found;++n)found=w.changed(cfg);
    CHECK(found);
    Table current;
    CHECK(w.full(cfg,current));
    auto seen=findProc(current,a.target().pid);
    CHECK(seen&&seen->pp==parent.pid&&seen->name==L"pytest.exe");
    Table handoff;
    w.reset({parent});
    for(int i=0;i<3&&handoff.empty();i++)w.changed(cfg,&handoff);
    CHECK(findProc(handoff,a.target().pid));
    CHECK(descendants(handoff,cfg,{parent}).size()==2);
    CHECK(descendants(handoff,cfg,{}).empty());
    w.reset({parent},&current);
    for(int i=0;i<3;i++)CHECK(!w.changed(cfg));
    std::printf("candidate scan %u ms\n",w.period());
    w.reset({parent,a.target()});
    for(int n=0;n<3;n++)CHECK(!w.changed(cfg));
    w.reset({parent});
    cfg.excluded.push_back(L"pytest.exe");
    for(int n=0;n<3;n++)CHECK(!w.changed(cfg));
    parent.role=Role::Desktop;w.reset({parent});
    for(int n=0;n<3;n++)CHECK(!w.changed(Config{}));
    CHECK(GetThreadPriority(a.thread.h)==THREAD_PRIORITY_NORMAL);
    return 0;
}
int bursts(const Str& exe){
    Worker a(exe),b(exe),outside(exe);
    CHECK(a.proc&&b.proc&&outside.proc);
    Control c;CHECK(c.start(15,5,true,true));
    Stats s=c.update({a.target(),b.target()});
    CHECK(s.groups==2&&s.capped==2&&s.lead<0);
    SetEvent(a.burn.h);SetEvent(b.burn.h);
    for(int i=0;i<6&&s.heavy<2;i++){Sleep(290);s=c.update({},false);}
    CHECK(s.heavy==2&&s.lead>=0&&c.effectiveCap()<=8);
    BOOL assigned=FALSE;
    CHECK(GetThreadPriority(outside.thread.h)==THREAD_PRIORITY_NORMAL);
    CHECK(IsProcessInJob(outside.proc.h,nullptr,&assigned));
    CHECK(c.stop()==0);
    CHECK(GetThreadPriority(a.thread.h)==THREAD_PRIORITY_NORMAL&&GetThreadPriority(b.thread.h)==THREAD_PRIORITY_NORMAL);
    CHECK(c.start(15,5,false,false));
    s=c.update({b.target(),a.target()});
    CHECK(s.capped==2&&s.groups==2&&s.lead<0&&c.effectiveCap()==15);
    CHECK(c.stop()==0);
    SetEvent(a.stop.h);SetEvent(b.stop.h);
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
    CHECK(d.detect({{pid,1,L"azurpromilia.exe"}},c)==Game::Azur);
    CHECK(d.detect({{pid,1,L"launcher.exe"}},c)==Game::None);
    CHECK(d.detect({{pid,1,L"example.exe"}},c)==Game::Custom);
    CHECK(d.detect({{pid,7,L"client-win64-shipping.exe"},{7,1,L"wuthering waves.exe"}},c)==Game::Waves);
    CHECK(d.detect({{pid,7,L"client-win64-shipping.exe"},{7,1,L"unknown.exe"}},c)==Game::None);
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
int staggerTest(const Str& exe){
    Worker a(exe),b(exe),c(exe),other(exe);
    CHECK(a.proc&&b.proc&&c.proc&&other.proc);
    BOOL originalMember=FALSE;
    CHECK(IsProcessInJob(other.proc.h,nullptr,&originalMember));
    auto targets=std::vector<Target>{a.target(),b.target(),c.target()};
    Control ctl;
    lowMemoryFixture=true;
    for(bool focus:{false,true}){
        CHECK(ctl.start(5,5,true,true,true,focus));
        CHECK(ctl.update({}).memLevel==0);
        Sleep(970);
        Stats s=ctl.update(targets);
        CHECK(s.capped==3&&s.groups==3&&s.memLevel==2&&ctl.effectiveCap()==5);
        CHECK(focus?(s.focus==2&&s.peers==2&&s.lead100==456):(!s.focus&&!s.peers&&!s.lead100));
        CHECK(!s.error&&!s.limited);
        CHECK(GetThreadPriority(other.thread.h)==THREAD_PRIORITY_NORMAL);
        BOOL member=FALSE;
        CHECK(IsProcessInJob(other.proc.h,nullptr,&member)&&member==originalMember);
        Sleep(1300);
        auto quiet=ctl.update({},false);
        CHECK(!quiet.focus&&quiet.lead==-1);
        CHECK(ctl.stop()==0);
        CHECK(GetThreadPriority(a.thread.h)==THREAD_PRIORITY_NORMAL);
        CHECK(GetThreadPriority(b.thread.h)==THREAD_PRIORITY_NORMAL);
        CHECK(GetThreadPriority(c.thread.h)==THREAD_PRIORITY_NORMAL);
    }
    CHECK(ctl.start(5,5,false,true,true,true));
    auto fixed=ctl.update(targets);
    CHECK(!fixed.memLevel&&!fixed.focus&&fixed.capped==3);
    CHECK(!ctl.stop());
    CHECK(ctl.start(0));
    auto soft=ctl.update(targets);
    CHECK(!soft.focus&&!soft.capped&&!soft.lead100);
    CHECK(!ctl.stop());
    lowMemoryFixture=false;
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
static Str menuText(HMENU m,UINT id){
    wchar_t s[128]{};
    GetMenuStringW(m,id,s,ARRAYSIZE(s),MF_BYCOMMAND);
    return s;
}
static bool hasHan(const Str& s){return s.find_first_of(L"中文")!=Str::npos||
    std::any_of(s.begin(),s.end(),[](wchar_t c){return c>=0x3400&&c<=0x9fff;});}
int languageTest(const Str& dir){
    const Str file=dir+L"\\CodexGameMode.ini";
    Language ui;
    CHECK(Language::read(file)==LangSystem);
    CHECK(GetFileAttributesW(file.c_str())==INVALID_FILE_ATTRIBUTES);
    ui.select(LangSystem,0x0804);CHECK(ui.chinese);
    ui.select(LangSystem,0x0404);CHECK(ui.chinese);
    ui.select(LangSystem,0x0409);CHECK(!ui.chinese);
    ui.select(LangSystem,0x0411);CHECK(!ui.chinese);
    CHECK(WritePrivateProfileStringW(L"Interface",L"Language",L"unknown",file.c_str()));
    CHECK(Language::read(file)==LangSystem);
    Config cfg;Stats s{};
    s.lowered=s.threads=1;s.shellBudget=468;s.shells=1;
    s.focus=2;s.peers=1;s.memLevel=2;s.avail=914;s.lead=2;s.heavy=2;
    s.limited=3;s.assignFail=s.openFail=s.full=1;s.skipped=2;
    for(UINT choice:{LangEnglish,LangChinese,LangSystem}){
        ui.select(choice,choice==LangChinese?0x0409:0x0804);
        CHECK(ui.chinese==(choice!=LangEnglish));
        CHECK(ui.save(file));
        CHECK(Language::read(file)==choice);
        CHECK(!ui.save(dir+L"\\missing\\unwritable.ini"));
        CHECK(Language::read(file)==choice);
        CHECK(hasHan(ui.title())==ui.chinese);
        CHECK(Str(ui.code())==(ui.chinese?L"zh-CN":L"en"));
        HMENU menu=ui.menu(Auto,cfg,true,true,false,1);CHECK(menu);
        CHECK(GetMenuDefaultItem(menu,FALSE,0)==Info);
        CHECK(menuText(menu,Soft)==(ui.chinese?L"仅降低优先级":L"Priority only"));
        CHECK(menuText(menu,Off)==(ui.chinese?L"暂停并恢复原速":L"Pause and restore"));
        for(UINT id:{Info,Auto,Force,Off,Minimize,Shell,Soft,StartLogin,Edit,Reload,Exit}){
            Str label=menuText(menu,id);
            CHECK(!label.empty()&&hasHan(label)==ui.chinese);
        }
        HMENU sub=nullptr;
        for(int j=0;j<GetMenuItemCount(menu);j++)if(auto h=GetSubMenu(menu,j)){
            sub=h;
            wchar_t name[64]{};GetMenuStringW(menu,j,name,64,MF_BYPOSITION);
            CHECK(Str(name)==(ui.chinese?L"语言":L"Language"));
        }
        CHECK(sub&&GetMenuItemCount(sub)==3);
        CHECK(menuText(sub,LangEnglish)==L"English"&&menuText(sub,LangChinese)==L"简体中文");
        CHECK(hasHan(menuText(sub,LangSystem))==ui.chinese);
        for(UINT id:{LangEnglish,LangChinese,LangSystem})
            CHECK(bool(GetMenuState(sub,id,MF_BYCOMMAND)&MF_CHECKED)==(id==choice));
        CHECK(GetMenuState(menu,Auto,MF_BYCOMMAND)&MF_CHECKED);
        CHECK(GetMenuState(menu,StartLogin,MF_BYCOMMAND)&MF_CHECKED);
        CHECK(DestroyMenu(menu));
        menu=ui.menu(Off,cfg,false,false,true,-1);CHECK(menu);
        CHECK(GetMenuState(menu,Off,MF_BYCOMMAND)&MF_CHECKED);
        CHECK(GetMenuState(menu,Soft,MF_BYCOMMAND)&MF_CHECKED);
        for(UINT id:{Minimize,Shell,StartLogin})CHECK(GetMenuState(menu,id,MF_BYCOMMAND)&MF_GRAYED);
        CHECK(DestroyMenu(menu));
        for(Game game:{Game::Azur,Game::Waves,Game::Steam,Game::Fullscreen,Game::Custom,Game::Manual}){
            StatusView status{ui,s,game,Auto,true,false,true,1};
            CHECK(hasHan(ui.game(game))==ui.chinese);
            CHECK(hasHan(ui.token(game))==ui.chinese);
            CHECK(ui.chinese||!wcschr(ui.token(game),L' '));
            Str tip=status.tip(status.state(),true);
            CHECK(tip.size()<128&&hasHan(tip)==ui.chinese);
            Str report=status.report(cfg,15,5,L"reopened",false);
            CHECK(report.find(ui.game(game))!=Str::npos);
            CHECK(hasHan(report)==ui.chinese);
            CHECK(report.find(L"4.68%")!=Str::npos&&report.find(L"914 MiB")!=Str::npos);
            CHECK(report.find(ui.chinese?L"1 个进程 · 1 个线程":L"1 process · 1 thread")!=Str::npos);
        }
        for(auto state:{L"wait",L"pending",L"hidden",L"already",L"reopened",L"retry",L"closed",L"failed",L"off",L"skip"})
            CHECK(hasHan(ui.windowLabel(state,false))==ui.chinese);
        for(UINT mode:{Auto,Off,Force}){
            StatusView status{ui,s,Game::None,mode,false,mode==Force,true,2};
            CHECK(hasHan(status.state())==ui.chinese);
            CHECK(hasHan(status.report(cfg,0,0,L"off",false))==ui.chinese);
        }
    }
    CHECK(DeleteFileW(file.c_str()));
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
    if(policy()||gamePolicy()||policyV12()||policyV13()||policyV14())return 1;
    Str dir=folder()+L"\\fixture-"+std::to_wstring(GetCurrentProcessId());
    CHECK(CreateDirectoryW(dir.c_str(),nullptr));
    CHECK(languageTest(dir)==0);
    Str exe=dir+L"\\pytest.exe";CHECK(CopyFileW(selfPath().c_str(),exe.c_str(),TRUE));
    int rc=processes(exe)||capTest(exe)||crashTest(exe)||reusedSlots(exe)||shellPolicy(exe)||watchTest(exe)||bursts(exe)||staggerTest(exe);
    DeleteFileW(exe.c_str());RemoveDirectoryW(dir.c_str());
    if(!rc)std::printf("PASS: %u checks\n",tests);
    return rc;
}
