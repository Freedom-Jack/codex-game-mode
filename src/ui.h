#pragma once
#include "control.h"

// Keep menu command IDs stable. Changing language must never trigger a mode change.
enum Cmd:UINT {Auto=101,Force,Off,Soft,Info,Reload,StartLogin,Exit,Edit,Minimize,Shell,
               LangSystem,LangEnglish,LangChinese};

struct Language {
    UINT choice=LangSystem;
    bool chinese=false;
    static UINT read(const Str& file){
        wchar_t value[32]{};
        GetPrivateProfileStringW(L"Interface",L"Language",L"auto",value,ARRAYSIZE(value),file.c_str());
        if(!_wcsicmp(value,L"en"))return LangEnglish;
        if(!_wcsicmp(value,L"zh-CN"))return LangChinese;
        return LangSystem;
    }
    static Str path(){return folder()+L"\\CodexGameMode.ini";}
    void select(UINT setting,LANGID windows){
        choice=setting;
        chinese=choice==LangChinese||(choice==LangSystem&&PRIMARYLANGID(windows)==LANG_CHINESE);
    }
    void load(){select(read(path()),GetUserDefaultUILanguage());}
    bool save(const Str& file)const{
        const auto value=choice==LangEnglish?L"en":choice==LangChinese?L"zh-CN":L"auto";
        return WritePrivateProfileStringW(L"Interface",L"Language",value,file.c_str())&&read(file)==choice;
    }
    const wchar_t* text(const wchar_t* en,const wchar_t* zh)const{return chinese?zh:en;}
    const wchar_t* title()const{return text(L"Codex Game Mode",L"Codex 游戏模式");}
    const wchar_t* code()const{return chinese?L"zh-CN":L"en";}
    const wchar_t* game(Game g)const{
        switch(g){
        case Game::Azur:return text(L"Azur Promilia",L"蓝色星原");
        case Game::Waves:return text(L"Wuthering Waves",L"鸣潮");
        case Game::Custom:return text(L"Custom game",L"自定义游戏");
        case Game::Steam:return text(L"Steam game",L"Steam 游戏");
        case Game::Fullscreen:return text(L"Fullscreen game",L"全屏游戏");
        case Game::Manual:return text(L"Manual mode",L"手动");
        default:return L"";
        }
    }
    // The CLI is space-delimited. Keep existing Chinese game labels for
    // Chinese users, and supply single-token identifiers in English.
    const wchar_t* token(Game g)const{
        if(chinese)return game(g);
        switch(g){
        case Game::Azur:return L"AzurPromilia";
        case Game::Waves:return L"WutheringWaves";
        case Game::Custom:return L"Custom";
        case Game::Steam:return L"Steam";
        case Game::Fullscreen:return L"Fullscreen";
        case Game::Manual:return L"Manual";
        default:return L"";
        }
    }
    const wchar_t* windowLabel(const wchar_t* state,bool minimized)const{
        if(minimized||!wcscmp(state,L"hidden"))return text(L"Minimized",L"已收起");
        if(!wcscmp(state,L"off"))return text(L"Off",L"关闭");
        if(!wcscmp(state,L"reopened"))return text(L"Reopened",L"已重新展开");
        if(!wcscmp(state,L"already"))return text(L"Already minimized",L"原已收起");
        if(!wcscmp(state,L"pending"))return text(L"Minimizing…",L"正在收起…");
        if(!wcscmp(state,L"retry"))return text(L"Waiting to retry",L"等待重试");
        if(!wcscmp(state,L"skip"))return text(L"Skipped",L"已跳过");
        if(!wcscmp(state,L"closed"))return text(L"Window closed",L"窗口已关闭");
        if(!wcscmp(state,L"failed"))return text(L"Could not minimize",L"未能收起");
        return text(L"On",L"开启");
    }
    void message(HWND owner,const Str& body,UINT icon)const{
        const auto lang=chinese?MAKELANGID(LANG_CHINESE,SUBLANG_CHINESE_SIMPLIFIED):
                                MAKELANGID(LANG_ENGLISH,SUBLANG_ENGLISH_US);
        if(!MessageBoxExW(owner,body.c_str(),title(),MB_OK|icon,WORD(lang)))
            MessageBoxW(owner,body.c_str(),title(),MB_OK|icon);
    }
    HMENU menu(UINT mode,const Config& cfg,bool minimize,bool shell,bool soft,int login)const{
        HMENU m=CreatePopupMenu();
        if(!m)return nullptr;
        auto add=[&](UINT cmd,const wchar_t* label,UINT flags=0){AppendMenuW(m,MF_STRING|flags,cmd,label);};
        auto split=[&](){AppendMenuW(m,MF_SEPARATOR,0,nullptr);};
        add(Info,text(L"Show status",L"查看运行状态"));SetMenuDefaultItem(m,Info,FALSE);
        split();
        add(Auto,text(L"Detect games automatically",L"自动识别游戏"));
        add(Force,text(L"Always prioritize games",L"始终为游戏让行"));
        add(Off,text(L"Pause and restore",L"暂停并恢复原速"));
        CheckMenuRadioItem(m,Auto,Off,mode,MF_BYCOMMAND);
        split();
        add(Minimize,text(L"Minimize Codex while gaming",L"游戏在前台时最小化 Codex"),
            (minimize?MF_CHECKED:0)|(!cfg.minimize||mode!=Auto?MF_GRAYED:0));
        add(Shell,text(L"Limit busy PowerShell jobs",L"限制高负载 PowerShell"),
            (shell?MF_CHECKED:0)|(!cfg.shellCap||!cfg.cap||soft?MF_GRAYED:0));
        add(Soft,text(L"Priority only",L"仅降低优先级"),(soft||!cfg.cap?MF_CHECKED:0)|(!cfg.cap?MF_GRAYED:0));
        split();
        add(StartLogin,text(L"Start at sign-in",L"登录 Windows 时启动"),login>0?MF_CHECKED:login<0?MF_GRAYED:0);
        if(HMENU languages=CreatePopupMenu()){
            AppendMenuW(languages,MF_STRING,LangSystem,text(L"Use Windows language",L"跟随系统"));
            AppendMenuW(languages,MF_STRING,LangEnglish,L"English");
            AppendMenuW(languages,MF_STRING,LangChinese,L"简体中文");
            CheckMenuRadioItem(languages,LangSystem,LangChinese,choice,MF_BYCOMMAND);
            if(!AppendMenuW(m,MF_POPUP,reinterpret_cast<UINT_PTR>(languages),text(L"Language",L"语言")))
                DestroyMenu(languages);
        }
        add(Edit,text(L"Edit settings…",L"编辑设置…"));
        add(Reload,text(L"Reload settings",L"重新加载设置"));
        split();add(Exit,text(L"Exit and restore",L"退出并恢复原速"));
        return m;
    }
};

// Pure formatting. No polling, disk reads or tool reclassification on a language switch.
struct StatusView {
    const Language& lang;
    const Stats& stats;
    Game reason;
    UINT mode;
    bool active,failed,invalid;
    unsigned restoreErrors;
    const wchar_t* text(const wchar_t* en,const wchar_t* zh)const{return lang.text(en,zh);}
    Str state()const{
        if(failed)return text(L"Recovery unavailable",L"恢复保护未就绪");
        if(active)return Str(text(L"Active · ",L"正在让行 · "))+lang.game(reason);
        if(mode==Off)return text(L"Paused",L"已暂停");
        return text(L"Standby",L"自动待命");
    }
    Str tip(const Str& heading,bool warning)const{
        Str s=Str(lang.title())+L" | "+heading;
        if(active)s+=Str(text(L"\nLower priority  ",L"\n降优先级  "))+std::to_wstring(stats.lowered)+
            text(L"  ·  Capped  ",L"  ·  限速  ")+std::to_wstring(stats.capped);
        if(warning)s+=text(L"\nDouble-click for details",L"\n部分功能受限，双击查看");
        return s;
    }
    Str report(const Config& cfg,int cap,int effective,const wchar_t* win,bool minimized)const{
        Str s=state();
        auto line=[&](const wchar_t* en,const wchar_t* zh,const Str& value){
            s+=L"\n";s+=text(en,zh);s+=L"   ";s+=value;
        };
        auto number=[](unsigned n){return std::to_wstring(n);};
        if(failed)s+=text(L"\nLimits were skipped because the recovery helper could not start.",
                         L"\n恢复进程未能启动，已跳过限速。");
        if(invalid)s+=text(L"\nCheck config.json and reload settings.",L"\n设置文件无效，请修正后重新加载。");
        s+=L"\n";
        line(L"Lower priority",L"降低调度优先级",number(stats.lowered)+
             text(stats.lowered==1?L" process · ":L" processes · ",L" 个进程 · ")+
             number(stats.threads)+text(stats.threads==1?L" thread":L" threads",L" 个线程"));
        line(L"Capped processes",L"受 CPU 上限约束的进程",number(stats.capped));
        line(L"Maximum CPU budget",L"开发任务最高预算",cap?number(cap)+L"%":Str(text(L"Off",L"关闭")));
        if(effective){
            line(L"Current CPU budget",L"当前 CPU 预算",number(effective)+L"%"+
                (cfg.adaptive?text(L" (adaptive)",L"（自动）"):text(L" (fixed)",L"（固定）")));
            line(L"Busy groups",L"重负载组",number(stats.heavy)+(stats.lead>=0?text(L" (rotating)",L"（轮流优先）"):L""));
        }
        if(stats.memLevel||stats.avail){
            line(L"Available memory",L"可用内存",number(stats.avail)+L" MiB"+
                (stats.memLevel==2?text(L" (very low)",L"（紧张）"):stats.memLevel?text(L" (low)",L"（偏低）"):L""));
            if(stats.focus)line(L"Memory scheduling",L"内存错峰",Str(text(L"1 lead group · ",L"1 组优先 · 另 "))+number(stats.peers)+
                                text(stats.peers==1?L" peer":L" peers",L" 组保留额度"));
        }
        wchar_t amount[32]{};
        StringCchPrintfW(amount,ARRAYSIZE(amount),L"%u.%02u%%",stats.shellBudget/100,stats.shellBudget%100);
        line(L"PowerShell",L"PowerShell",number(stats.shells)+text(L" capped · ",L" 个受限 · ")+amount);
        line(L"Auto-minimize",L"自动最小化",lang.windowLabel(win,minimized));
        if(active&&cap&&!effective)s+=text(L"\nCPU limits unavailable. Using priority only.",
                                          L"\n系统不支持当前限制，已退回仅降低优先级模式。");
        if(stats.limited){
            line(L"Pending admission",L"无法加入限速组",number(stats.limited));
            s+=Str(text(L" (open ",L"（打开失败 "))+number(stats.openFail)+text(L", assign ",L"，入组失败 ")+
               number(stats.assignFail)+text(L", full ",L"，无空组 ")+number(stats.full)+text(L")",L"）");
        }
        if(stats.skipped)line(L"Inaccessible or exited",L"无权限或已退出",number(stats.skipped));
        if(restoreErrors)line(L"Unconfirmed restorations",L"未确认恢复",number(restoreErrors));
        s+=L"\n";
        line(L"Built-in games",L"内置游戏",Str(lang.game(Game::Waves))+text(L", ",L"、")+lang.game(Game::Azur));
        line(L"Steam and fullscreen detection",L"Steam 游戏库及全屏游戏识别",
             cfg.dynamic?text(L"On",L"开启"):text(L"Off",L"关闭"));
        return s;
    }
};
