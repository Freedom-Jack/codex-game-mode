#include "../src/base.h"
#include <psapi.h>
// Reproduce only the memory signal, without consuming the user's free RAM.
static BOOL SimulatedPressure(LPMEMORYSTATUSEX p){
    p->ullTotalPhys=16ULL<<30;p->ullAvailPhys=1ULL<<30;return TRUE;
}
#define GlobalMemoryStatusEx SimulatedPressure
#include "../src/control.h"
#undef GlobalMemoryStatusEx
#include <array>
constexpr int N=3, blocks=128;
constexpr size_t words=16384;
static DWORD build(int seq,unsigned loops){
    // Build sorted runs in 64 KiB chunks. Release the complete 8 MiB index on exit.
    auto v=static_cast<unsigned*>(VirtualAlloc(nullptr,blocks*words*4,MEM_RESERVE,PAGE_READWRITE));
    if(!v)return 0;
    unsigned seed=1703+seq;
    for(int i=0;i<blocks;i++){
        auto p=v+i*words;
        if(!VirtualAlloc(p,words*sizeof(unsigned),MEM_COMMIT,PAGE_READWRITE))return 0;
        for(int j=0;j<int(words);j++){seed=seed*1664525u+1013904223u;p[j]=seed;}
        for(unsigned j=0;j<loops;j++){
            for(size_t k=0;k<words;k++)p[k]^=seed+j*0x37a1U;
            std::sort(p,p+words);
        }
    }
    DWORD result=71;
    for(size_t j=0;j<words*blocks;j++)result=result*31u+v[j];
    VirtualFree(v,0,MEM_RELEASE);
    return result;
}
static double ms(){
    LARGE_INTEGER t{},f{};QueryPerformanceCounter(&t);QueryPerformanceFrequency(&f);
    return 1000.0*double(t.QuadPart)/double(f.QuadPart);
}
int run(int id,bool focus,unsigned loops,DWORD (&gold)[N]){
    MEMORYSTATUSEX m{};m.dwLength=sizeof(m);
    if(!GlobalMemoryStatusEx(&m)||m.ullAvailPhys<(448ULL<<20))return 9;
    Control controller;
    if(!controller.start(5,5,true,true,true,focus))return 2;
    controller.update({});
    SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
    Handle gate(CreateEventW(&sa,TRUE,FALSE,nullptr));
    std::vector<Target> t;
    Handle children[N];
    for(int j=0;j<N;j++){
        wchar_t opt[120]{};
        StringCchPrintfW(opt,120,L" --index %p %d %u",gate.h,j,loops);
        auto exe=selfPath();Str cmd=L"\""+exe+L"\""+opt;
        STARTUPINFOW si{};si.cb=sizeof(si);PROCESS_INFORMATION pi{};
        if(!CreateProcessW(exe.c_str(),cmd.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi))return 3;
        CloseHandle(pi.hThread);children[j].reset(pi.hProcess);
        t.push_back({pi.dwProcessId,born(pi.hProcess),Role::Tool});
    }
    Sleep(980);
    auto first=controller.update(t);
    if(first.memLevel!=2||first.capped!=N||first.groups!=N||(focus&&first.focus!=2))return 4;
    double t0=ms(),last=t0,peak=0,weighted=0,two=0,lead=0,peakPrivate=0,peakDelta=0;int updates=0;
    std::array<size_t,N> before{};
    for(int i=0;i<N;i++){
        PROCESS_MEMORY_COUNTERS_EX p{};
        if(!GetProcessMemoryInfo(children[i].h,(PROCESS_MEMORY_COUNTERS*)&p,sizeof(p)))return 8;
        before[i]=p.PrivateUsage;
    }
    SetEvent(gate.h);
    double update=t0+300;
    for(;;){
        Sleep(40);double now=ms();
        int live=0,ramped=0;double total=0,mem=0,delta=0;
        for(int j=0;j<N;j++){
            auto& child=children[j];
            if(WaitForSingleObject(child.h,0)!=WAIT_TIMEOUT)continue;
            PROCESS_MEMORY_COUNTERS_EX p{};
            if(!GetProcessMemoryInfo(child.h,(PROCESS_MEMORY_COUNTERS*)&p,sizeof(p))){
                if(WaitForSingleObject(child.h,0)!=WAIT_OBJECT_0)return 13;
                continue;
            }
            live++;total+=p.WorkingSetSize/1048576.;mem+=p.PrivateUsage/1048576.;
            double d=(double(p.PrivateUsage)-before[j])/1048576.;
            if(d>=4.0)ramped++;
            delta+=d;
        }
        if(ramped>=2)two+=now-last;
        peak=std::max(peak,total);peakPrivate=std::max(peakPrivate,mem);peakDelta=std::max(peakDelta,delta);
        weighted+=total*(now-last);last=now;
        if(live<N&&!lead)lead=now-t0;
        if(!live)break;
        if(now>=update){
            auto s=controller.update({},false);update=now+300;
            if(s.limited||s.error||!controller.healthy()||s.memLevel!=2)return 6;
            if(s.focus==2)updates++;
        }
        if(now-t0>60000)return 10;
    }
    if(controller.stop())return 7;
    for(int j=0;j<N;j++){
        DWORD result=0;
        if(!GetExitCodeProcess(children[j].h,&result)||!result||result==STILL_ACTIVE)return 11;
        if(id==0)gold[j]=result;
        if(result!=gold[j])return 12;
    }
    std::printf("%d,%d,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%d,%lu,%lu,%lu\n",id,int(focus),
        last-t0,lead,peak,peakPrivate,peakDelta,weighted/(last-t0),two,updates,gold[0],gold[1],gold[2]);
    std::fflush(stdout);
    return 0;
}
int wmain(int argc,wchar_t** argv){
    if(argc>1&&Str(argv[1])==L"--guard")return guardMain(wcsstr(GetCommandLineW(),L"--guard "));
    if(argc==5&&Str(argv[1])==L"--index"){
        HANDLE gate=nullptr;
        if(swscanf_s(argv[2],L"%p",&gate)!=1||WaitForSingleObject(gate,20000)!=WAIT_OBJECT_0)return 0;
        ExitProcess(build(_wtoi(argv[3]),_wtoi(argv[4])));
    }
    DWORD gold[N]{};
    std::puts("trial,focus,wallMS,firstMS,peakWS,peakPrivate,additionalPrivate,averageWS,overlapMS,focusTicks,h1,h2,h3");
    for(int i=0;i<8;i++){
        int result=run(i,i%4==1||i%4==2,4,gold);
        if(result){std::fprintf(stderr,"error %d Win32 %lu\n",result,GetLastError());return result;}
        Sleep(220);
    }
    return 0;
}
