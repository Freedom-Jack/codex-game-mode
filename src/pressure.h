#pragma once
#include "base.h"

// Sample only while gaming. Require two consecutive high samples, then
// sustained relief before returning a level. A sleep/resume gap starts over.
struct Pressure {
    int level=0,load=-1;
    unsigned high=0,critical=0;
    ULONGLONG cool=0,at=0;
    Stamp idle=0,total=0;
    void observe(int percent,ULONGLONG now){
        load=percent;
        high=load>=80?std::min(2u,high+1):0;
        critical=load>=94?std::min(2u,critical+1):0;
        int demand=critical>=2?2:high>=2?1:0;
        if(demand>level){level=demand;cool=0;return;}
        if(!level||load>(level==2?85:70)){cool=0;return;}
        if(!cool)cool=now;
        if(now-cool>=3500){--level;cool=0;}
    }
    void sample(ULONGLONG now){
        if(at&&now-at<200)return;
        FILETIME i{},k{},u{};
        if(!GetSystemTimes(&i,&k,&u)){*this=Pressure{};return;}
        Stamp di=ftime(i),dt=ftime(k)+ftime(u);
        if(at&&now-at<=5000&&dt>total&&di>=idle&&di-idle<=dt-total){
            Stamp span=dt-total;
            observe(int(((span-(di-idle))*100+span/2)/span),now);
        }else *this=Pressure{};
        at=now;idle=di;total=dt;
    }
    int budget(int ceiling,int heavy)const{
        if(level==2)return std::min(ceiling,5);
        if(level==1||heavy>=2)return std::min(ceiling,8);
        return ceiling;
    }
};

// Observe headroom only. Never trim working sets or set memory limits.
struct MemoryPressure {
    unsigned available=0,low=0,tight=0;
    int level=0;
    ULONGLONG last=0,relief=0;
    void observe(unsigned totalMiB,unsigned freeMiB,ULONGLONG now){
        if(!totalMiB||freeMiB>totalMiB){*this=MemoryPressure{};return;}
        if(last&&now-last<900)return;
        if(last&&now-last>5000)*this=MemoryPressure{};
        last=now;available=freeMiB;
        unsigned soft=std::min(1536u,totalMiB/10);
        unsigned hard=std::min(1152u,totalMiB/14);
        low=freeMiB<=soft?std::min(2u,low+1):0;
        tight=freeMiB<=hard?std::min(2u,tight+1):0;
        int next=tight==2?2:low==2?1:0;
        if(next>level){level=next;relief=0;return;}
        if(!level||freeMiB<(level==2?hard:soft)+256){relief=0;return;}
        if(!relief)relief=now;
        if(now-relief>=5000){--level;relief=0;}
    }
    void sample(ULONGLONG now){
        if(last&&now-last<900)return;
        MEMORYSTATUSEX m{};m.dwLength=sizeof(m);
        if(GlobalMemoryStatusEx(&m))
            observe(unsigned(m.ullTotalPhys>>20),unsigned(m.ullAvailPhys>>20),now);
        else *this=MemoryPressure{};
    }
    int limit(int budget)const{
        return level?std::min(budget,level==2?5:8):budget;
    }
};

constexpr int INITIAL_GROUPS=12;
constexpr int GROUPS=INITIAL_GROUPS+4; // Four on-demand slots for incompatible jobs.
enum class Miss { None,Open,Assign,Full };
struct Admission {
    unsigned failures=0;
    ULONGLONG next=0;
    Miss reason=Miss::None;
    DWORD error=0;
    void failed(Miss why,DWORD code,ULONGLONG now){
        reason=why;error=code;
        failures=std::min(5u,failures+1);
        next=now+(1800ULL<<(failures-1));
    }
    bool due(ULONGLONG now,bool freed)const{
        return now>=next||(freed&&reason==Miss::Full);
    }
};
// Only admitted jobs are sampled. These are logical byte counts, including
// cached I/O, not disk latency or a list of files. Stale samples don't count.
struct JobDemand {
    ULONGLONG tick=0,read=0,written=0,ioUntil=0,progressUntil=0;
    void observe(ULONGLONG r,ULONGLONG w,ULONGLONG now){
        if(tick&&now>tick&&now-tick<=3000&&r>=read&&w>=written){
            const auto threshold=(8ULL<<20)*(now-tick)/1000;
            if(r-read>=threshold||w-written>=threshold){
                ioUntil=now+1800;
                progressUntil=now+1500;
            }
        }else ioUntil=0;
        tick=now;read=r;written=w;
    }
    void sample(HANDLE job,ULONGLONG now){
        if(tick&&now-tick<900)return;
        JOBOBJECT_BASIC_AND_IO_ACCOUNTING_INFORMATION a{};
        if(QueryInformationJobObject(job,JobObjectBasicAndIoAccountingInformation,&a,sizeof(a),nullptr))
            observe(a.IoInfo.ReadTransferCount,a.IoInfo.WriteTransferCount,now);
        else {read=written=~0ULL;tick=now;ioUntil=0;}
    }
};
struct Rotation {
    int lead=-1;
    int cursor=-1;
    ULONGLONG since=0;
    // Limit the time until a continuously busy peer gets its next turn.
    // The controller ticks at about 300 ms. No blocking or extra timer.
    static unsigned window(int level,int n){
        if(!level)return 2100;
        unsigned steps=level==2?15u:12u;
        return 300u*std::min(steps,48u/unsigned(std::max(1,n)));
    }
    // Keep every group runnable. In memory pressure let one worker get
    // through its memory-intensive phase before the others catch up.
    void distribute(int (&amount)[GROUPS],const bool (&heavy)[GROUPS],
                    const bool (&shell)[GROUPS],int maxShell,ULONGLONG now,bool constrained=false,int focus=0){
        int n=0,shellSum=0;
        for(int i=0;i<GROUPS;i++){
            if(heavy[i]&&amount[i])++n;
            if(shell[i])shellSum+=amount[i];
        }
        if(n<2){lead=-1;return;}
        unsigned duration=focus?window(focus,n):(constrained?3000u:2100u);
        if(lead<0||!heavy[lead]||!amount[lead]||now-since>=duration){
            for(int k=1;k<=GROUPS;k++){
                int next=((focus?cursor:lead)+k)%GROUPS;
                if(heavy[next]&&amount[next]){cursor=lead=next;since=now;break;}
            }
        }
        for(int i=0;i<GROUPS;++i)if(i!=lead&&heavy[i]){
            int give=amount[i]/2;
            if(focus){
                int divisor=focus==2?8:3;
                int keep=std::max(12,(amount[i]+divisor-1)/divisor);
                give=std::max(0,amount[i]-keep);
            }
            if(shell[lead]&&!shell[i])give=std::min(give,std::max(0,maxShell-shellSum));
            amount[i]-=give;amount[lead]+=give;
            shellSum+=give*(int(shell[lead])-int(shell[i]));
        }
    }
};
