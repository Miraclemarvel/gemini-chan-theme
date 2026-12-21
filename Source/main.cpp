#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <ole2.h>
#include <shellapi.h>
#include <uiautomation.h>
#include "gallery.h"
#include "quota.h"
#include "character.h"
#include "bubble.h"
#include "controller.h"

using winrt::com_ptr;
using winrt::check_hresult;
static wstring env(const wchar_t* name){
    wchar_t path[32768]; auto n=GetEnvironmentVariableW(name,path,32768);
    if(!n||n>=32768)throw std::runtime_error("environment");
    return {path,n};
}
static DWORD pidOf(HWND h){
    DWORD pid=0; GetWindowThreadProcessId(h,&pid); return pid;
}
static bool mainWindow(HWND h){
    wchar_t cls[128]={};
    return IsWindowVisible(h) && !GetWindow(h,GW_OWNER) && GetClassNameW(h,cls,128) && wstring(cls)==L"Chrome_WidgetWin_1";
}
struct Target {
    fs::path exe;
    DWORD pid=0;
    HWND window=nullptr;
    HANDLE process=nullptr;
    bool find(){
        window=nullptr;
        EnumWindows([](HWND h,LPARAM param)->BOOL{
            auto& t=*reinterpret_cast<Target*>(param);
            if(!mainWindow(h))return TRUE;
            DWORD pid=pidOf(h);
            if(!pid || (t.pid && pid!=t.pid))return TRUE;
            if(!t.process){
                HANDLE proc=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,pid);
                if(!proc)return TRUE;
                wchar_t file[32768];DWORD n=32768;std::error_code ec;
                if(!QueryFullProcessImageNameW(proc,0,file,&n)||!fs::equivalent(t.exe,file,ec)){
                    CloseHandle(proc);return TRUE;
                }
                t.process=proc;t.pid=pid;
            }
            t.window=h;
            return FALSE;
        },reinterpret_cast<LPARAM>(this));
        return window!=nullptr;
    }
    ~Target(){if(process)CloseHandle(process);}
};

// Read only the top level document URL, never the chat text, title or input.
static bool localPage(const wstring& url){
    return url.rfind(L"http://127.0.0.1:",0)==0 || url.rfind(L"http://localhost:",0)==0;
}
static wstring conversation(const wstring& url){
    if(!localPage(url))return {};
    size_t path=url.find(L'/',7);
    if(path==wstring::npos||url.compare(path,3,L"/c/"))return {};
    size_t start=path+3;
    auto id=url.substr(start,url.find_first_of(L"?#/",start)-start);
    if(id.size()!=36)return {};
    for(size_t i=0;i<id.size();++i){
        if(i==8||i==13||i==18||i==23){if(id[i]!=L'-')return {};}
        else if(!iswxdigit(id[i]))return {};
    }
    return id;
}

struct Reader {
    com_ptr<IUIAutomation> ui;
    com_ptr<IUIAutomationCondition> condition;
    com_ptr<IUIAutomationElement> document;
    HWND owner=nullptr;
    Reader(){
        check_hresult(CoCreateInstance(CLSID_CUIAutomation8,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(ui.put())));
        VARIANT v{};v.vt=VT_BSTR;v.bstrVal=SysAllocString(L"RootWebArea");
        auto hr=ui->CreatePropertyCondition(UIA_AutomationIdPropertyId,v,condition.put());
        VariantClear(&v);check_hresult(hr);
    }
    static wstring url(IUIAutomationElement* doc) {
        VARIANT value{};
        wstring result;
        if(SUCCEEDED(doc->GetCurrentPropertyValue(UIA_ValueValuePropertyId,&value))&&value.vt==VT_BSTR&&value.bstrVal)
            result=value.bstrVal;
        VariantClear(&value);
        return result;
    }
    wstring read(HWND h) {
        if(owner!=h){owner=h;document=nullptr;}
        if(document){
            auto value=url(document.get());
            if(localPage(value))return value;
            document=nullptr;
        }
        com_ptr<IUIAutomationElement> root;
        if(FAILED(ui->ElementFromHandle(h,root.put()))||!root)return {};
        com_ptr<IUIAutomationElementArray> docs;
        if(FAILED(root->FindAll(TreeScope_Descendants,condition.get(),docs.put()))||!docs)return {};
        int count=0; docs->get_Length(&count);
        for(int i=0;i<count;++i){
            com_ptr<IUIAutomationElement> candidate;
            if(FAILED(docs->GetElement(i,candidate.put()))||!candidate)continue;
            auto value=url(candidate.get());
            if(localPage(value)){document=candidate;return value;}
        }
        return {};
    }
};

static ULONGLONG due=0;
static void CALLBACK changed(HWINEVENTHOOK,DWORD type,HWND h,LONG object,LONG,DWORD,DWORD){
    if(!h || (type==EVENT_OBJECT_NAMECHANGE && object!=OBJID_WINDOW))return;
    if(!due)due=GetTickCount64()+55;
}
static int watch(const Paths& p, Target& target,HANDLE stop){
    Reader reader;
    quota::Gdi gdi;
    quota::Popup popup(p,target.pid);
    HWINEVENTHOOK name=SetWinEventHook(EVENT_OBJECT_NAMECHANGE,EVENT_OBJECT_NAMECHANGE,nullptr,changed,target.pid,0,WINEVENT_OUTOFCONTEXT);
    HWINEVENTHOOK focus=SetWinEventHook(EVENT_OBJECT_FOCUS,EVENT_OBJECT_FOCUS,nullptr,changed,target.pid,0,WINEVENT_OUTOFCONTEXT);
    HWINEVENTHOOK front=SetWinEventHook(EVENT_SYSTEM_FOREGROUND,EVENT_SYSTEM_FOREGROUND,nullptr,changed,target.pid,0,WINEVENT_OUTOFCONTEXT);
    logLine(p,name && focus && front?"attached":"attached; events limited");
    HANDLE wait[]={target.process,stop};
    wstring last;
    bool seenRoute=false, unavailable=false,inChat=false;
    unsigned failures=0;
    ULONGLONG checkAt=0;
    try{refreshColumns(p);}catch(...){logLine(p,"startup column refresh skipped");}
    try{syncExistingArt(p);}catch(...){logLine(p,"startup artwork check skipped");}
    for(;;){
        auto now=GetTickCount64();
        auto next=due?std::min(due,checkAt):checkAt;
        // A cold launch may show a splash before the hub publishes its connection record.
        if(gdi.token&&seenRoute)next=std::min(next,popup.step(target.window,inChat,now));
        now=GetTickCount64();
        auto result=MsgWaitForMultipleObjectsEx(2,wait,DWORD(next<=now?0:next-now),QS_ALLINPUT,MWMO_INPUTAVAILABLE);
        if(result==WAIT_OBJECT_0 || result==WAIT_OBJECT_0+1 || result==WAIT_FAILED)break;
        MSG msg;
        while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
            TranslateMessage(&msg);DispatchMessageW(&msg);
        }
        now=GetTickCount64();
        const bool event=due && now>=due;
        if(now<checkAt&&!event)continue;
        due=0;
        // Check early to coincide with AGY navigation. If focus moved before
        // the route changed, recheck once; unchanged routes never draw twice.
        checkAt=now+(event?170:3000);
        auto active=GetForegroundWindow();
        if(active && pidOf(active)==target.pid && mainWindow(active))target.window=active;
        if(!IsWindow(target.window)||pidOf(target.window)!=target.pid){if(!target.find())continue;}
        if(seenRoute && pidOf(active)!=target.pid && !event)continue;
        auto url=reader.read(target.window);
        if(url.empty()){
            inChat=false;
            if(!unavailable){logLine(p,"waiting for document");unavailable=true;}
            if(!seenRoute)checkAt=now+800;
            continue;
        }
        if(!seenRoute || unavailable)logLine(p,"document ready");
        unavailable=false;
        auto current=conversation(url);
        inChat=!current.empty();
        if(!inChat||current!=last)popup.reset();
        if(!seenRoute){
            seenRoute=true;last=current;
            logLine(p,current.empty()?"initial other view":"initial chat");
            continue;
        }
        if(current.empty() || current==last)continue;
        try{
            auto verdict=draw(p);
            logLine(p,verdict);
            last=current;failures=0;
        }catch(...){
            if(++failures<3)checkAt=now+500;
            else{logLine(p,"skipped: check preset, gallery or file access");last=current;failures=0;}
        }
    }
    if(name)UnhookWinEvent(name);
    if(focus)UnhookWinEvent(focus);
    if(front)UnhookWinEvent(front);
    logLine(p,"detached");
    return 0;
}

int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR cmd,int){
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const wchar_t* eventName=L"Local\\GeminiChan.Companion.Stop";
    if(wstring(cmd)==L"--stop"){
        auto h=OpenEventW(EVENT_MODIFY_STATE,FALSE,eventName);
        if(h){SetEvent(h);CloseHandle(h);}
        return 0;
    }
    try {
        Paths p{env(L"LOCALAPPDATA"),env(L"APPDATA"),env(L"USERPROFILE")};
        Target target{p.local/L"Programs/Antigravity/Antigravity.exe"};
        if(wstring(cmd)==L"--launch"){
            auto r=ShellExecuteW(nullptr,L"open",target.exe.c_str(),nullptr,target.exe.parent_path().c_str(),SW_SHOWNORMAL);
            if(INT_PTR(r)<=32)return 2;
        }
        auto stop=CreateEventW(nullptr,TRUE,FALSE,eventName);
        if(!stop || GetLastError()==ERROR_ALREADY_EXISTS)return 0;
        fs::create_directories(p.dir);
        for(int i=0;i<120&&!target.find();++i)
            if(WaitForSingleObject(stop,250)==WAIT_OBJECT_0)return 0;
        if(!target.process){logLine(p,"no AGY window");return 0;}
        try{
            winrt::init_apartment(winrt::apartment_type::multi_threaded);
            return watch(p,target,stop);
        }catch(...){logLine(p,"initialization or monitoring failed");return 3;}
    }catch(...){return 1;}
}
