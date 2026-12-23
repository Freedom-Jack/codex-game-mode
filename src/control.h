#pragma once
#include "window.h"
#include "pressure.h"

#include <unordered_map>
#include <winternl.h>

// Batch enumeration avoids thousands of calls to Thread32Next while gaming.
// Keep the SDK Toolhelp path for systems with a different native ABI.
struct ThreadRow {DWORD pid,tid;LONG base;};
template<class Members>
bool batchThreads(const Members& members,std::vector<ThreadRow>& out){
    using Query=NTSTATUS(NTAPI*)(SYSTEM_INFORMATION_CLASS,PVOID,ULONG,PULONG);
    static auto fn=[](){
        FARPROC p=GetProcAddress(GetModuleHandleW(L"ntdll.dll"),"NtQuerySystemInformation");
        Query q=nullptr;static_assert(sizeof(q)==sizeof(p));memcpy(&q,&p,sizeof(q));return q;
    }();
    if(!fn)return false;
    static ULONG size=1024*1024;
    struct Block{
        void* mem;
        ~Block(){if(mem)VirtualFree(mem,0,MEM_RELEASE);}
    };
    using P=SYSTEM_PROCESS_INFORMATION;using T=SYSTEM_THREAD_INFORMATION;
    for(int attempt=0;attempt<3;++attempt){
        Block buf{VirtualAlloc(nullptr,size,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE)};
        if(!buf.mem)return false;
        ULONG need=0;
        NTSTATUS st=fn(SystemProcessInformation,buf.mem,size,&need);
        if(st<0){
            if(need<=size||need>8*1024*1024)return false;
            size=need+65536;continue;
        }
        if(need>size)return false;
        size_t offset=0;
        while(offset+sizeof(P)<=need){
            const auto p=reinterpret_cast<const P*>(static_cast<const BYTE*>(buf.mem)+offset);
            size_t span=p->NextEntryOffset?p->NextEntryOffset:need-offset;
            if(span<sizeof(P)||offset+span>need||p->NumberOfThreads>(span-sizeof(P))/sizeof(T))return false;
            DWORD pid=HandleToULong(p->UniqueProcessId);
            if(members.count(pid)){
                auto thread=reinterpret_cast<const T*>(p+1);
                for(ULONG j=0;j<p->NumberOfThreads;j++){
                    if(pid!=HandleToULong(thread[j].ClientId.UniqueProcess))return false;
                    out.push_back({pid,HandleToULong(thread[j].ClientId.UniqueThread),thread[j].BasePriority});
                }
            }
            if(!p->NextEntryOffset)return true;
            offset+=span;
        }
        return false;
    }
    return false;
}
// Don't lower the process class: children can inherit that change and outlive
// this program. A normal thread at -2 and a below-normal process at 0 have the
// same base priority (6). Only record exact thread identities that we changed.
struct Mark {DWORD pid,tid;Stamp start;};
struct Recovery {HANDLE jobs[GROUPS];Mark rows[4096];OwnedWindow desktop;};
inline bool setRate(HANDLE job,int rate){
    JOBOBJECT_CPU_RATE_CONTROL_INFORMATION a{};
    if(!rate){
        JOBOBJECT_CPU_RATE_CONTROL_INFORMATION current{};
        if(QueryInformationJobObject(job,JobObjectCpuRateControlInformation,&current,sizeof(current),nullptr)&&
           !(current.ControlFlags&JOB_OBJECT_CPU_RATE_CONTROL_ENABLE))return true;
    }
    if(rate){a.ControlFlags=JOB_OBJECT_CPU_RATE_CONTROL_ENABLE|JOB_OBJECT_CPU_RATE_CONTROL_HARD_CAP;
             a.CpuRate=DWORD(rate);}
    if(!SetInformationJobObject(job,JobObjectCpuRateControlInformation,&a,sizeof(a)))return false;
    JOBOBJECT_CPU_RATE_CONTROL_INFORMATION read{};
    if(!QueryInformationJobObject(job,JobObjectCpuRateControlInformation,&read,sizeof(read),nullptr))return false;
    return rate?(read.ControlFlags==a.ControlFlags&&read.CpuRate==a.CpuRate):
                !(read.ControlFlags&JOB_OBJECT_CPU_RATE_CONTROL_ENABLE);
}

inline Stamp threadStart(HANDLE t){
    FILETIME a{},b{},c{},d{};
    return GetThreadTimes(t,&a,&b,&c,&d)?ftime(a):0;
}
inline unsigned undo(Recovery* state,Handle* local=nullptr){
    unsigned errors=restoreDesktop(state->desktop)?0u:1u;
    for(int i=0;i<GROUPS;++i){
        HANDLE h=local?local[i].h:state->jobs[i];
        if(h&&!setRate(h,0))++errors;
    }
    for(auto& r:state->rows){
        if(!r.pid)continue;
        Handle t(OpenThread(THREAD_QUERY_INFORMATION|THREAD_SET_INFORMATION,FALSE,r.tid));
        if(!t){
            if(GetLastError()!=ERROR_INVALID_PARAMETER){++errors;continue;}
        }else if(GetProcessIdOfThread(t.h)==r.pid&&threadStart(t.h)==r.start&&
                 GetThreadPriority(t.h)==THREAD_PRIORITY_LOWEST){
            if(!SetThreadPriority(t.h,THREAD_PRIORITY_NORMAL)){++errors;continue;}
        }
        r.pid=0;
    }
    return errors;
}
// A dormant copy owns duplicated handles, never polls or scans. If the tray is
// killed, the kernel wakes it to release the cap and restore the recorded PIDs.
inline int guardMain(const wchar_t* s){
    HANDLE parent=nullptr,done=nullptr,ready=nullptr,file=nullptr;
    if(swscanf_s(s,L"--guard %p %p %p %p",&parent,&done,&ready,&file)!=4)return 3;
    auto data=static_cast<Recovery*>(MapViewOfFile(file,FILE_MAP_WRITE,0,0,sizeof(Recovery)));
    if(!data||!parent||!done||!SetEvent(ready))return 4;
    HANDLE events[]={done,parent};
    DWORD ret=WaitForMultipleObjects(2,events,FALSE,INFINITE);
    if(ret==WAIT_OBJECT_0+1){
        for(int i=0;i<3&&undo(data);++i)Sleep(50);
    }
    UnmapViewOfFile(data);return 0;
}
struct Guard {
    Handle stop,child,file;
    Recovery* state=nullptr;
    bool alive()const{return child&&WaitForSingleObject(child.h,0)==WAIT_TIMEOUT;}
    bool begin(Handle (&jobs)[GROUPS]){
        SECURITY_ATTRIBUTES sa{sizeof(SECURITY_ATTRIBUTES),nullptr,TRUE};
        Handle parent(OpenProcess(SYNCHRONIZE,TRUE,GetCurrentProcessId()));
        Handle ready(CreateEventW(&sa,TRUE,FALSE,nullptr));
        stop.reset(CreateEventW(&sa,TRUE,FALSE,nullptr));
        file.reset(CreateFileMappingW(INVALID_HANDLE_VALUE,&sa,PAGE_READWRITE,0,sizeof(Recovery),nullptr));
        if(!file||!parent||!ready||!stop)return false;
        state=static_cast<Recovery*>(MapViewOfFile(file.h,FILE_MAP_WRITE,0,0,sizeof(Recovery)));
        if(!state)return false;
        wchar_t args[256]{};
        StringCchPrintfW(args,ARRAYSIZE(args),L" --guard %p %p %p %p",parent.h,stop.h,ready.h,file.h);
        Str exe=selfPath(),cmd=L"\""+exe+L"\""+args;
        STARTUPINFOEXW si{};si.StartupInfo.cb=sizeof(si);
        SIZE_T bytes=0;InitializeProcThreadAttributeList(nullptr,1,0,&bytes);
        std::vector<unsigned char> storage(bytes);
        si.lpAttributeList=reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
        if(!InitializeProcThreadAttributeList(si.lpAttributeList,1,0,&bytes))return false;
        HANDLE allow[4+GROUPS]={parent.h,stop.h,ready.h,file.h};
        size_t n=4;
        for(int i=0;i<GROUPS;i++)if(jobs[i]){state->jobs[i]=jobs[i].h;allow[n++]=jobs[i].h;}
        PROCESS_INFORMATION pi{};
        bool ok=UpdateProcThreadAttribute(si.lpAttributeList,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,allow,
                    sizeof(HANDLE)*n,nullptr,nullptr)&&
                CreateProcessW(exe.c_str(),cmd.data(),nullptr,nullptr,TRUE,
                    EXTENDED_STARTUPINFO_PRESENT|CREATE_NO_WINDOW,nullptr,nullptr,&si.StartupInfo,&pi);
        DeleteProcThreadAttributeList(si.lpAttributeList);
        if(!ok)return false;
        CloseHandle(pi.hThread);child.reset(pi.hProcess);
        HANDLE wait[]={ready.h,child.h};
        return WaitForMultipleObjects(2,wait,FALSE,5000)==WAIT_OBJECT_0;
    }
    // Publish the guard's copy before a fresh job can be used. Only empty
    // jobs may be retired. Keeping the guard dormant avoids polling.
    bool replaceEmpty(int slot,HANDLE fresh){
        HANDLE remote=nullptr;
        if(!DuplicateHandle(GetCurrentProcess(),fresh,child.h,&remote,0,FALSE,DUPLICATE_SAME_ACCESS))return false;
        HANDLE old=InterlockedExchangePointer(&state->jobs[slot],remote);
        if(old)DuplicateHandle(child.h,old,nullptr,nullptr,0,FALSE,DUPLICATE_CLOSE_SOURCE);
        return true;
    }
    void end(){
        if(stop)SetEvent(stop.h);
        if(child)WaitForSingleObject(child.h,1500);
        child.reset();stop.reset();file.reset();
        if(state){UnmapViewOfFile(state);state=nullptr;}
    }
    ~Guard(){end();}
};


struct Stats {unsigned lowered=0,capped=0,skipped=0,limited=0,threads=0,groups=0;DWORD error=0;unsigned shells=0,shellBudget=0,heavy=0;int lead=-1,load=-1,level=0,memLevel=0;
    unsigned avail=0,openFail=0,assignFail=0,full=0;
    unsigned focus=0,peers=0,lead100=0,ioBusy=0;
};

// Amounts are in hundredths of a percent of machine capacity. A busy shell
// gets a slice of the existing cap, never an additional budget on top of it.
struct Budget {
    int tools,standby,shells;
};
inline Budget shares(int total,int shellMax,int busyTools,int waitingTools,int busyShells){
    if(total<=0)return {};
    int waiting=waitingTools?std::min(50,total/std::max(1,waitingTools+busyTools+busyShells)):0;
    if(!busyTools&&!busyShells)return {0,waitingTools?total/waitingTools:0,0};
    int room=total-waitingTools*waiting;
    int shell=busyShells?std::min(shellMax/busyShells,room/(busyTools+busyShells)):0;
    return {busyTools?(room-busyShells*shell)/busyTools:0,waiting,shell};
}
inline bool sustained(Stamp ticks,Stamp elapsed,bool shell){
    // Two thresholds keep brief startup and waiting jobs out of the quota.
    if(shell)return ticks>=1500000&&ticks>=elapsed/6;
    return ticks>=300000&&ticks>=elapsed/10;
}
class Control {
    Handle jobs[GROUPS];
    Guard guard;
    bool enabled=false,capReady=false;
    int rate=0,current=0,shellRate=0,allocated[GROUPS]{};
    Pressure pressure;
    MemoryPressure memory;
    bool memoryAware=true;
    bool memoryStagger=true;
    JobDemand demand[GROUPS]{};
    Rotation rotation;
    bool adaptive=true,stagger=true;
    bool shellGroup[GROUPS]{};
    DWORD jobError=0;
    bool occupied[GROUPS]{};
    DesktopPolicy display;
    static Handle freshJob(){
        SECURITY_ATTRIBUTES sa{sizeof(SECURITY_ATTRIBUTES),nullptr,TRUE};
        Handle h(CreateJobObjectW(&sa,nullptr));
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION opts{};
        opts.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_SILENT_BREAKAWAY_OK;
        if(h&&!SetInformationJobObject(h.h,JobObjectExtendedLimitInformation,&opts,sizeof(opts)))h.reset();
        return h;
    }
    bool recycle(){
        bool freed=false;
        for(int i=0;i<GROUPS;++i){
            if(!occupied[i]||!jobs[i])continue;
            JOBOBJECT_BASIC_ACCOUNTING_INFORMATION q{};
            if(!QueryInformationJobObject(jobs[i].h,JobObjectBasicAccountingInformation,&q,sizeof(q),nullptr)||
               q.ActiveProcesses)continue;
            // A now-empty job may still belong to its former sandbox hierarchy.
            auto fresh=freshJob();
            if(fresh&&guard.replaceEmpty(i,fresh.h)){
                jobs[i]=std::move(fresh);allocated[i]=0;occupied[i]=false;freed=true;
                demand[i]={};
                if(rotation.lead==i)rotation.lead=-1;
            }
        }
        return freed;
    }
    struct Item {
        Target id;
        Handle proc;
        int group=-1;
        bool denied=false;
        unsigned active=0;
        Stamp previous=0;
        ULONGLONG hotUntil=0,heavyUntil=0;
        bool deferred=false;
        Admission retry{};
        Stamp sample=0;
    };
    std::unordered_map<DWORD,Item> items;
    struct Recorded {Mark* mark;bool seen;};
    std::unordered_map<DWORD,Recorded> tracked;
    size_t cursor=0;
    void admit(Item& item){
        const bool shell=item.id.powerShell&&item.id.role==Role::Shell;
        if(!capReady||(shell?!shellRate:item.id.role!=Role::Tool))return;
        // Both rights are required by AssignProcessToJobObject. No termination
        // requests or kill-on-close flags are used. Separate incompatible job
        // hierarchies and split a single budget between their occupied groups.
        Handle p(OpenProcess(PROCESS_SET_QUOTA|PROCESS_TERMINATE|PROCESS_QUERY_LIMITED_INFORMATION,
                              FALSE,item.id.pid));
        if(!p){item.retry.failed(Miss::Open,GetLastError(),GetTickCount64());return;}
        if(born(p.h)!=item.id.start){
            item.retry.failed(Miss::Open,ERROR_INVALID_PARAMETER,GetTickCount64());return;
        }
        DWORD error=ERROR_NO_SYSTEM_RESOURCES;
        bool empty=false;
        // Prefer a previous membership on resume: a Windows job cannot be
        // detached from a live process. Avoid stacking new limits on it.
        for(int i=0;i<GROUPS;++i)if(jobs[i]&&occupied[i]&&shellGroup[i]==shell){
            BOOL member=FALSE;
            if(IsProcessInJob(p.h,jobs[i].h,&member)&&member){
                item.group=i;item.retry={};return;
            }
        }
        // Keep two slots for incompatible hierarchies. Prefer separate jobs
        // for independent workers while space permits. Share if necessary.
        for(int pass=0;pass<3;++pass)for(int i=0;i<GROUPS;++i){
            if(!jobs[i]||(occupied[i]&&shellGroup[i]!=shell))continue;
            int order=occupied[i]?1:(stagger&&i<INITIAL_GROUPS-2?0:2);
            if(pass!=order)continue;
            empty|=!occupied[i];
            if(AssignProcessToJobObject(jobs[i].h,p.h)){
                item.group=i;occupied[i]=true;shellGroup[i]=shell;item.retry={};return;
            }
            error=GetLastError();
        }
        // Never add rights or try to escape an existing sandbox. Only expand
        // if all current jobs are occupied and none could share this process.
        if(!empty)for(int i=INITIAL_GROUPS;i<GROUPS;i++)if(!jobs[i]){
            auto fresh=freshJob();
            if(!fresh||!guard.replaceEmpty(i,fresh.h)){error=GetLastError();break;}
            jobs[i]=std::move(fresh);
            if(AssignProcessToJobObject(jobs[i].h,p.h)){
                item.group=i;occupied[i]=true;shellGroup[i]=shell;item.retry={};return;
            }
            error=GetLastError();empty=true;break;
        }
        item.retry.failed(empty?Miss::Assign:Miss::Full,error,GetTickCount64());
    }
    void allocate(Stats& s){
        if(!capReady)return;
        const ULONGLONG now=GetTickCount64();
        if(memoryAware){
            memory.sample(now);
            s.avail=memory.available;s.memLevel=memory.level;
        }
        const int level=memoryStagger?memory.level:0;
        bool busy[GROUPS]{},hot[GROUPS]{},heavy[GROUPS]{};
        for(auto& it:items){
            auto& x=it.second;if(x.group<0)continue;
            const int slot=x.group;
            busy[slot]=true;
            FILETIME start{},end{},k{},u{};
            if(GetProcessTimes(x.proc.h,&start,&end,&k,&u)){
                Stamp cpu=ftime(k)+ftime(u);
                Stamp delta=cpu>=x.previous?cpu-x.previous:0;
                if(!x.hotUntil){
                    x.hotUntil=now+1800;
                    // Stagger simultaneous compiler starts before the second
                    // CPU reading. Metered hosts have a separate admission test.
                    if(level&&x.id.role==Role::Tool&&!x.id.metered)
                        x.heavyUntil=now+1200;
                }
                if(level&&(!x.previous||delta>=20000u))
                    demand[slot].progressUntil=now+1200;
                // A throttled peer can stay below the original busy threshold
                // even when fully runnable. Do not drop it out of rotation.
                const bool progressing=level&&x.heavyUntil>now&&delta>=20000u;
                if(x.previous&&(progressing||delta>=(x.id.powerShell?150000u:80000u))){
                    x.hotUntil=now+2400;
                    if(delta>=300000||x.heavyUntil>now)x.heavyUntil=now+2400;
                }
                x.previous=cpu?cpu:1;
            }
            if(now<x.hotUntil)hot[slot]=true;
            if(now<x.heavyUntil)heavy[slot]=true;
        }
        int activeTools=0,waiting=0,shells=0;
        for(int i=0;i<GROUPS;++i){
            if(!busy[i]||!level)demand[i]={};
            if(!busy[i])continue;
            if(level){
                auto& d=demand[i];
                d.sample(jobs[i].h,now);
                if(now<d.ioUntil){hot[i]=heavy[i]=true;++s.ioBusy;}
                // Hand off early if the leader blocks waiting on another job.
                if(heavy[i]&&d.progressUntil&&now>=d.progressUntil&&now>=d.ioUntil){
                    heavy[i]=false;
                    // A cold shell has no quota. Keep its normal grace period
                    // instead of dropping the cap on the first quiet sample.
                    if(!shellGroup[i])hot[i]=false;
                }
            }
            if(shellGroup[i]){if(hot[i])++shells;}
            else if(hot[i])++activeTools;
            else ++waiting;
            if(hot[i]&&heavy[i])++s.heavy;
        }
        if(adaptive)pressure.sample(now);
        s.level=pressure.level;s.load=pressure.load;
        current=adaptive?pressure.budget(rate,int(s.heavy)):rate;
        if(memoryAware)current=memory.limit(current);
        auto plan=shares(current*100,shellRate*100,activeTools,waiting,shells);
        int amount[GROUPS]{};
        for(int i=0;i<GROUPS;++i){
            amount[i]=!busy[i]?0:shellGroup[i]?(hot[i]?plan.shells:0):
                      hot[i]?plan.tools:plan.standby;
            heavy[i]=hot[i]&&heavy[i];
        }
        if(stagger)rotation.distribute(amount,heavy,shellGroup,shellRate*100,now,memory.level>0,level);
        s.lead=rotation.lead;
        if(level&&s.lead>=0){
            s.focus=unsigned(level);s.peers=s.heavy-1;
            s.lead100=unsigned(amount[s.lead]);
        }
        // Shrink before expanding, including on leader handoff.
        for(int pass=0;pass<2;++pass)for(int i=0;i<GROUPS;++i){
            if(!jobs[i])continue;
            int share=amount[i];
            if((share<allocated[i])!=(pass==0))continue;
            if(allocated[i]==share)continue;
            if(!setRate(jobs[i].h,share)){
                jobError=GetLastError();
                for(auto& h:jobs)if(h)setRate(h.h,0);
                capReady=false;
                return;
            }
            allocated[i]=share;
        }
        s.groups=activeTools+waiting+shells;
        for(int i=0;i<GROUPS;i++)if(shellGroup[i])s.shellBudget+=unsigned(amount[i]);
    }
    void schedule(Stats& stats){
        if(items.empty()&&tracked.empty())return;
        std::vector<ThreadRow> rowsNow;rowsNow.reserve(1024);
        if(!batchThreads(items,rowsNow)){
            rowsNow.clear();
            Handle snap(CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0));
            THREADENTRY32 entry{};entry.dwSize=sizeof(entry);
            if(!snap||!Thread32First(snap.h,&entry)){++stats.skipped;return;}
            do{
                if(items.count(entry.th32OwnerProcessID))
                    rowsNow.push_back({entry.th32OwnerProcessID,entry.th32ThreadID,entry.tpBasePri});
            }while(Thread32Next(snap.h,&entry));
            if(GetLastError()!=ERROR_NO_MORE_FILES){++stats.skipped;return;}
        }
        for(auto& kv:tracked)kv.second.seen=false;
        for(auto& kv:items){kv.second.active=0;kv.second.denied=false;}
        for(auto entry:rowsNow){
            DWORD tid=entry.tid,pid=entry.pid;
            auto found=items.find(pid);if(found==items.end())continue;
            auto& item=found->second;
            auto it=tracked.find(tid);
            if(it!=tracked.end()&&it->second.mark->pid==pid){
                it->second.seen=true;++item.active;continue;
            }
            // Only change normal threads. Leave the UI, audio and other
            // explicitly prioritized threads alone.
            if(entry.base!=8||GetPriorityClass(item.proc.h)!=NORMAL_PRIORITY_CLASS)continue;
            if(tracked.size()>=ARRAYSIZE(guard.state->rows)){item.denied=true;continue;}
            Handle thread(OpenThread(THREAD_QUERY_INFORMATION|THREAD_SET_INFORMATION,FALSE,tid));
            if(!thread){if(GetLastError()==ERROR_ACCESS_DENIED)item.denied=true;continue;}
            if(GetProcessIdOfThread(thread.h)!=pid||GetThreadPriority(thread.h)!=THREAD_PRIORITY_NORMAL)continue;
            Stamp start=threadStart(thread.h);
            if(!start||start<item.id.start||WaitForSingleObject(item.proc.h,0)!=WAIT_TIMEOUT)continue;
            auto& rows=guard.state->rows;
            while(rows[cursor].pid)cursor=(cursor+1)%ARRAYSIZE(rows);
            auto& mark=rows[cursor];
            mark.start=start;mark.tid=tid;MemoryBarrier();mark.pid=pid;MemoryBarrier();
            if(SetThreadPriority(thread.h,THREAD_PRIORITY_LOWEST)){
                if(it!=tracked.end())it->second.mark->pid=0;
                tracked[tid]={&mark,true};++item.active;
            }else{mark.pid=0;item.denied=true;}
        }
        {
            for(auto it=tracked.begin();it!=tracked.end();){
                if(!it->second.seen){it->second.mark->pid=0;it=tracked.erase(it);}
                else ++it;
            }
        }
    }
public:
    bool active()const{return enabled;}
    int effectiveCap()const{return capReady?current:0;}
    bool healthy()const{return enabled&&guard.alive();}
    bool minimized()const{
        return enabled&&guard.state&&guard.state->desktop.handle&&
            IsIconic(static_cast<HWND>(guard.state->desktop.handle));
    }
    const wchar_t* windowState()const{return enabled?display.state:L"off";}
    unsigned attempts()const{return enabled?display.gate.attempts:0;}
    void onForeground(HWND fg){
        if(enabled&&guard.state)display.focus(guard.state->desktop,fg);
    }
    void updateWindow(const std::vector<Target>& targets,DWORD game,bool allow){
        if(!healthy())return;
        if(allow)display.tick(guard.state->desktop,targets,game);
        else if(guard.state->desktop.handle)restoreDesktop(guard.state->desktop);
    }
    bool start(int cap,int shellCap=5,bool dynamic=true,bool rotate=true,bool lowMemory=true,bool focus=true){
        if(enabled)return healthy();
        pressure=Pressure{};memory=MemoryPressure{};memoryAware=dynamic&&lowMemory;
        memoryStagger=focus&&memoryAware&&rotate;
        for(auto& d:demand)d={};
        rotation=Rotation{};adaptive=dynamic;stagger=rotate;
        rate=current=cap;shellRate=std::min(cap,shellCap);jobError=0;display=DesktopPolicy{};
        if(cap){
            for(int i=0;i<INITIAL_GROUPS;i++)if(!jobs[i])jobs[i]=freshJob();
        }
        if(!guard.begin(jobs)){guard.end();return false;}
        enabled=true;
        if(cap&&adaptive)pressure.sample(GetTickCount64());
        capReady=cap&&jobs[0]&&setRate(jobs[0].h,cap*100);
        if(cap&&jobs[0]){
            if(!capReady)jobError=GetLastError();
            if(!setRate(jobs[0].h,0))capReady=false;
        }
        return true;
    }
    Stats update(const std::vector<Target>& targets,bool full=true){
        Stats s{};
        if(!healthy())return s;
        for(auto it=items.begin();it!=items.end();){
            if(WaitForSingleObject(it->second.proc.h,0)==WAIT_OBJECT_0)it=items.erase(it);
            else ++it;
        }
        bool freed=capReady&&full&&recycle();
        for(const auto& t:targets){
            if(!t.start||t.pid==GetCurrentProcessId()||t.role==Role::None||items.count(t.pid))continue;
            Handle p(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,t.pid));
            if(!p||born(p.h)!=t.start||items.size()>=512){++s.skipped;continue;}
            Item x{t,std::move(p)};
            DWORD before=GetPriorityClass(x.proc.h);
            if(before==NORMAL_PRIORITY_CLASS||before==BELOW_NORMAL_PRIORITY_CLASS||before==IDLE_PRIORITY_CLASS){
                if(capReady&&((t.metered&&t.role==Role::Tool)||
                   (t.role==Role::Shell&&t.powerShell&&shellRate)))x.deferred=true;
                else admit(x);
            }
            items.emplace(t.pid,std::move(x));
        }
        // Defer charging waiting command hosts and runtime bridges until busy.
        FILETIME wall{};GetSystemTimeAsFileTime(&wall);
        for(auto& kv:items){
            auto& x=kv.second;
            if(x.retry.reason!=Miss::None){
                if(x.retry.due(GetTickCount64(),freed))admit(x);
                continue;
            }
            if(!x.deferred)continue;
            FILETIME created{},end{},k{},u{};
            if(!GetProcessTimes(x.proc.h,&created,&end,&k,&u))continue;
            Stamp cpu=ftime(k)+ftime(u);
            Stamp elapsed=ftime(wall)-(x.sample?x.sample:x.id.start);
            if(cpu>=x.previous&&sustained(cpu-x.previous,elapsed,x.id.powerShell)){
                x.deferred=false;admit(x);
                x.hotUntil=x.heavyUntil=GetTickCount64()+2400;
            }
            x.previous=cpu;x.sample=ftime(wall);
        }
        allocate(s);if(full)schedule(s);
        for(auto& kv:items){
            auto& x=kv.second;
            if(x.active)++s.lowered;
            s.threads+=x.active;
            if(x.group>=0&&capReady&&allocated[x.group]){
                ++s.capped;
                if(x.id.powerShell)++s.shells;
            }
            if(x.denied)++s.skipped;
            if(x.retry.reason!=Miss::None){
                ++s.limited;
                if(x.retry.reason==Miss::Open)++s.openFail;
                if(x.retry.reason==Miss::Assign)++s.assignFail;
                if(x.retry.reason==Miss::Full)++s.full;
                if(!s.error)s.error=x.retry.error;
            }
        }
        if(!capReady){s.error=jobError;s.focus=s.peers=s.lead100=0;s.lead=-1;}
        return s;
    }
    unsigned stop(){
        if(!enabled)return 0;
        unsigned errors=undo(guard.state,jobs);
        if(errors)errors=undo(guard.state,jobs);
        enabled=false;capReady=false;
        for(int& share:allocated)share=0;
        tracked.clear();items.clear();guard.end();
        return errors;
    }
    void discardJobs(){if(!enabled)for(int i=0;i<GROUPS;i++){jobs[i].reset();occupied[i]=false;shellGroup[i]=false;}}
    ~Control(){stop();}
};
