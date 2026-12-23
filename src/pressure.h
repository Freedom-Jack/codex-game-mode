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

constexpr int GROUPS=12;
struct Rotation {
    int lead=-1;
    ULONGLONG since=0;
    // Start with fair shares. Temporarily transfer half of peer quotas to
    // one heavy group. Keep every group runnable and obey the shell ceiling.
    void distribute(int (&amount)[GROUPS],const bool (&heavy)[GROUPS],
                    const bool (&shell)[GROUPS],int maxShell,ULONGLONG now){
        int n=0,shellSum=0;
        for(int i=0;i<GROUPS;i++){
            if(heavy[i]&&amount[i])++n;
            if(shell[i])shellSum+=amount[i];
        }
        if(n<2){lead=-1;return;}
        if(lead<0||!heavy[lead]||!amount[lead]||now-since>=2100){
            for(int k=1;k<=GROUPS;k++){
                int next=(lead+k)%GROUPS;
                if(heavy[next]&&amount[next]){lead=next;since=now;break;}
            }
        }
        for(int i=0;i<GROUPS;++i)if(i!=lead&&heavy[i]){
            int give=amount[i]/2;
            if(shell[lead]&&!shell[i])give=std::min(give,std::max(0,maxShell-shellSum));
            amount[i]-=give;amount[lead]+=give;
            shellSum+=give*(int(shell[lead])-int(shell[i]));
        }
    }
};
