#pragma once
#include "base.h"

inline HICON controllerIcon(COLORREF hue){
    // Monochrome mask and 32-bit DIB drawn directly for crisp small tray icons.
    BITMAPV5HEADER b{};b.bV5Size=sizeof(b);b.bV5Width=32;b.bV5Height=-32;
    b.bV5Planes=1;b.bV5BitCount=32;b.bV5Compression=BI_BITFIELDS;
    b.bV5RedMask=0x00ff0000;b.bV5GreenMask=0x0000ff00;b.bV5BlueMask=0x000000ff;b.bV5AlphaMask=0xff000000;
    void* address=nullptr;
    HBITMAP color=CreateDIBSection(nullptr,reinterpret_cast<BITMAPINFO*>(&b),DIB_RGB_COLORS,&address,nullptr,0);
    if(!color)return nullptr;
    auto pixels=static_cast<DWORD*>(address);
    DWORD bg=(GetRValue(hue)<<16)|(GetGValue(hue)<<8)|GetBValue(hue);
    for(int y=0;y<32;y++)for(int x=0;x<32;x++){
        int dx=x<8?8-x:(x>23?x-23:0),dy=y<8?8-y:(y>23?y-23:0);
        bool plus=(x>=5&&x<=14&&y>=14&&y<=17)||(y>=11&&y<=20&&x>=8&&x<=11);
        bool dots=(x-23)*(x-23)+(y-13)*(y-13)<=6||(x-19)*(x-19)+(y-19)*(y-19)<=6;
        pixels[y*32+x]=dx*dx+dy*dy>64?0:(plus||dots?0xff102131:0xff000000|bg);
    }
    BYTE zeros[128]{};HBITMAP mask=CreateBitmap(32,32,1,1,zeros);
    ICONINFO info{TRUE,0,0,mask,color};HICON result=CreateIconIndirect(&info);
    DeleteObject(color);DeleteObject(mask);return result;
}
inline Str linkFile(){
    wchar_t w[MAX_PATH]{};
    if(FAILED(SHGetFolderPathW(nullptr,CSIDL_STARTUP,nullptr,SHGFP_TYPE_CURRENT,w)))return {};
    return Str(w)+L"\\CodexGameMode.lnk";
}
// Never overwrite or remove somebody else's shortcut.
inline int startupState(bool toggle=false){
    Str f=linkFile(),path=selfPath();if(f.empty())return -1;
    IShellLinkW* link=nullptr;
    if(FAILED(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&link))))return -1;
    IPersistFile* file=nullptr;
    int state=-1;
    if(SUCCEEDED(link->QueryInterface(IID_PPV_ARGS(&file)))){
        if(GetFileAttributesW(f.c_str())==INVALID_FILE_ATTRIBUTES){
            if(!toggle)state=0;
            else if(SUCCEEDED(link->SetPath(path.c_str()))&&SUCCEEDED(link->SetWorkingDirectory(folder().c_str()))&&
                    SUCCEEDED(file->Save(f.c_str(),TRUE)))state=1;
        }else{
            wchar_t current[MAX_PATH]{};
            if(SUCCEEDED(file->Load(f.c_str(),STGM_READ))&&
               SUCCEEDED(link->GetPath(current,MAX_PATH,nullptr,SLGP_RAWPATH))&&eq(path,current)){
                if(!toggle)state=1;
                else if(DeleteFileW(f.c_str()))state=0;
            }
        }
        file->Release();
    }
    link->Release();return state;
}
struct Tray {
    NOTIFYICONDATAW data{};
    HICON icons[3]{};
    bool shown=false;
    void init(HWND w,UINT msg){
        data.cbSize=sizeof(data);data.hWnd=w;data.uID=1;data.uFlags=NIF_MESSAGE|NIF_TIP|NIF_ICON;
        data.uCallbackMessage=msg;
        icons[0]=controllerIcon(RGB(170,198,225));
        icons[1]=controllerIcon(RGB(71,234,181));
        icons[2]=controllerIcon(RGB(255,183,84));
    }
    void update(int state,const Str& tip){
        if(shown&&data.hIcon==icons[state]&&tip==data.szTip)return;
        data.hIcon=icons[state];
        StringCchCopyW(data.szTip,ARRAYSIZE(data.szTip),tip.c_str());
        shown=Shell_NotifyIconW(shown?NIM_MODIFY:NIM_ADD,&data)!=FALSE;
    }
    void clear(){
        if(shown)Shell_NotifyIconW(NIM_DELETE,&data);
        shown=false;
        for(auto& icon:icons){if(icon)DestroyIcon(icon);icon=nullptr;}
    }
    ~Tray(){clear();}
};
