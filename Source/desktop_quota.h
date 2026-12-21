#pragma once
#include <winsock2.h>
#include <iphlpapi.h>
#include <tlhelp32.h>
#include <winhttp.h>
#include <future>
#include <chrono>
#pragma comment(lib,"iphlpapi.lib")
#pragma comment(lib,"winhttp.lib")

// Read-only integration with the user's already running Antigravity hub.
// No command-line tools, proxy, remote endpoint or credentials from other apps.
namespace quota::desktop {
struct Unavailable {};
struct IdentityChanged {};
inline void ensure(bool ok){if(!ok)throw Unavailable{};}
struct Handle{
    HANDLE h;
    explicit Handle(HANDLE v=nullptr):h(v){}
    Handle(const Handle&)=delete;
    ~Handle(){if(h&&h!=INVALID_HANDLE_VALUE)CloseHandle(h);}
};
struct Http{
    HINTERNET h=nullptr;
    Http()=default;
    Http(const Http&)=delete;
    ~Http(){if(h)WinHttpCloseHandle(h);}
};
template<class T> struct Erase{
    T& value;
    ~Erase(){if(!value.empty())SecureZeroMemory(value.data(),value.size()*sizeof(typename T::value_type));}
};
inline bool sameUser(HANDLE process){
    Handle ours,other;
    if(!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&ours.h)||
       !OpenProcessToken(process,TOKEN_QUERY,&other.h))return false;
    alignas(TOKEN_USER) BYTE a[sizeof(TOKEN_USER)+SECURITY_MAX_SID_SIZE]{},b[sizeof(TOKEN_USER)+SECURITY_MAX_SID_SIZE]{};
    DWORD n=0;
    return GetTokenInformation(ours.h,TokenUser,a,sizeof(a),&n)&&GetTokenInformation(other.h,TokenUser,b,sizeof(b),&n)&&
        EqualSid(reinterpret_cast<TOKEN_USER*>(a)->User.Sid,reinterpret_cast<TOKEN_USER*>(b)->User.Sid);
}
inline bool expectedImage(HANDLE process,const fs::path& expected){
    wchar_t path[32768];DWORD size=32768;
    std::error_code ec;
    return process&&QueryFullProcessImageNameW(process,0,path,&size)&&fs::equivalent(path,expected,ec);
}
inline DWORD parentOf(DWORD pid){
    Handle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0));
    PROCESSENTRY32W entry{};entry.dwSize=sizeof(entry);
    if(Process32FirstW(snapshot.h,&entry))do{
        if(entry.th32ProcessID==pid)return entry.th32ParentProcessID;
    }while(Process32NextW(snapshot.h,&entry));
    return 0;
}
inline bool ownsListener(DWORD pid,WORD port){
    ULONG size=0;
    if(GetExtendedTcpTable(nullptr,&size,FALSE,AF_INET,TCP_TABLE_OWNER_PID_LISTENER,0)!=ERROR_INSUFFICIENT_BUFFER)return false;
    vector<BYTE> data(size+4096);size=ULONG(data.size());
    if(GetExtendedTcpTable(data.data(),&size,FALSE,AF_INET,TCP_TABLE_OWNER_PID_LISTENER,0)!=NO_ERROR)return false;
    auto table=reinterpret_cast<MIB_TCPTABLE_OWNER_PID*>(data.data());
    for(DWORD i=0;i<table->dwNumEntries;++i){
        const auto& row=table->table[i];
        if(row.dwLocalAddr==0x0100007f&&row.dwLocalPort==_byteswap_ushort(port))return row.dwOwningPid==pid;
    }
    return false;
}
inline vector<fs::path> recentManifests(const Paths& paths){
    vector<std::pair<fs::file_time_type,fs::path>> records;
    for(auto& f:fs::directory_iterator(paths.home/L".gemini/antigravity/daemon")){
        std::error_code ec;
        if(f.path().extension()!=L".json" || !f.is_regular_file(ec) || f.is_symlink(ec) || f.file_size(ec)>8192)continue;
        auto t=f.last_write_time(ec);
        if(!ec)records.emplace_back(t,f.path());
    }
    std::sort(records.rbegin(),records.rend());
    vector<fs::path> result;
    for(auto& r:records){result.push_back(r.second);if(result.size()==12)break;}
    return result;
}
struct Channel {
    Handle server;
    DWORD pid=0;
    WORD port=0;
    Http session,connection;
    wstring header;
    ~Channel(){if(!header.empty())SecureZeroMemory(header.data(),header.size()*sizeof(wchar_t));}
    bool bind(const JsonObject& record,DWORD desktopPid,const fs::path& app){
        if(record.GetNamedString(L"subclientType",L"")!=L"hub")return false;
        const double proc=record.GetNamedNumber(L"pid",0),listen=record.GetNamedNumber(L"httpPort",0);
        if(!(proc>0&&proc<=MAXDWORD&&proc==DWORD(proc)&&listen>0&&listen<=65535&&listen==WORD(listen)))return false;
        Handle candidate(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,DWORD(proc)));
        if(!expectedImage(candidate.h,app/L"resources/bin/language_server.exe")||
            parentOf(DWORD(proc))!=desktopPid||!sameUser(candidate.h)||!ownsListener(DWORD(proc),WORD(listen)))return false;
        // Use only the per-run local IPC header supplied by the hub's own discovery record.
        auto value=record.GetNamedString(L"csrfToken",L"");
        if(value.empty()||value.size()>256||
           !std::all_of(value.begin(),value.end(),[](wchar_t c){return c>=33&&c<=126;}))return false;
        header.reserve(32+value.size());
        header=L"x-codeium-csrf-token: ";header.append(value.c_str(),value.size());
        server.h=candidate.h;candidate.h=nullptr;
        pid=DWORD(proc);port=WORD(listen);
        return true;
    }
    void open(const Paths& paths,DWORD desktopPid){
        auto app=paths.local/L"Programs/Antigravity";
        Handle parent(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,desktopPid));
        DWORD a=0,b=0;
        ensure(expectedImage(parent.h,app/L"Antigravity.exe")&&sameUser(parent.h)&&
            ProcessIdToSessionId(desktopPid,&a)&&ProcessIdToSessionId(GetCurrentProcessId(),&b)&&a==b);
        for(const auto& file:recentManifests(paths)){
            try{
                auto bytes=readFile(file);Erase<string> cleanup{bytes};
                if(bind(parse(bytes),desktopPid,app))break;
            }catch(...){continue;}
        }
        ensure(server.h!=nullptr);
        session.h=WinHttpOpen(L"GeminiChan/1.0",WINHTTP_ACCESS_TYPE_NO_PROXY,nullptr,nullptr,0);
        ensure(session.h&&WinHttpSetTimeouts(session.h,1000,1200,1500,6000));
        connection.h=WinHttpConnect(session.h,L"127.0.0.1",port,0);
        ensure(connection.h!=nullptr);
    }
    enum class Method { Account, Quota };
    JsonObject request(Method method,bool refresh=false)const{
        ensure(WaitForSingleObject(server.h,0)==WAIT_TIMEOUT&&ownsListener(pid,port));
        auto route=method==Method::Account?
            L"/exa.language_server_pb.LanguageServerService/GetUserStatus":
            L"/exa.language_server_pb.LanguageServerService/RetrieveUserQuotaSummary";
        Http req;
        req.h=WinHttpOpenRequest(connection.h,L"POST",route,nullptr,nullptr,nullptr,0);
        DWORD disabled=WINHTTP_DISABLE_REDIRECTS|WINHTTP_DISABLE_COOKIES|WINHTTP_DISABLE_AUTHENTICATION;
        ensure(req.h&&WinHttpSetOption(req.h,WINHTTP_OPTION_DISABLE_FEATURE,&disabled,sizeof(disabled)));
        ensure(WinHttpAddRequestHeaders(req.h,header.c_str(),DWORD(header.size()),WINHTTP_ADDREQ_FLAG_ADD)!=FALSE);
        const wchar_t* headers=L"Content-Type: application/json\r\nConnect-Protocol-Version: 1\r\n";
        string body=method==Method::Account?"{}":refresh?R"({"request":{},"forceRefresh":true})":R"({"request":{},"forceRefresh":false})";
        ensure(WinHttpSendRequest(req.h,headers,DWORD(-1),body.data(),DWORD(body.size()),DWORD(body.size()),0)&&
               WinHttpReceiveResponse(req.h,nullptr));
        DWORD code=0,sz=sizeof(code);
        ensure(WinHttpQueryHeaders(req.h,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&code,&sz,nullptr)&&code==200);
        string reply;reply.reserve(method==Method::Account?128*1024:4096);
        Erase<string> cleanup{reply};
        char chunk[8192];
        for(;;){
            DWORD n=0;
            ensure(WinHttpReadData(req.h,chunk,sizeof(chunk),&n)!=FALSE);
            if(!n)break;
            ensure(reply.size()+n<=1024*1024);
            reply.append(chunk,n);
            SecureZeroMemory(chunk,n);
        }
        return parse(reply);
    }
    void checkAccount(const wstring& expected)const{
        auto user=request(Method::Account).GetNamedObject(L"userStatus");
        wstring name(user.GetNamedString(L"email",L""));Erase<wstring> cleanup{name};
        for(auto& c:name)c=wchar_t(towlower(c));
        if(expected.empty()||name!=expected)throw IdentityChanged{};
    }
};
}
