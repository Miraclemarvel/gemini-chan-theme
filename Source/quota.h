#pragma once
#include <cmath>
#include <cwchar>
#include <memory>
#include "desktop_quota.h"

namespace quota {
struct Bucket {
    double remaining=-1;
    wstring reset;
};
struct Group {
    wstring name;
    Bucket shortTerm,week;
};
using Data=vector<Group>;

inline wstring localReset(const wstring& iso) {
    if(iso.size()<20 || iso.back()!=L'Z')return {};
    int y,m,d,h,n,s;
    if(swscanf_s(iso.c_str(),L"%d-%d-%dT%d:%d:%d",&y,&m,&d,&h,&n,&s)!=6)return {};
    if(y<2000||y>2200||m<1||m>12||d<1||d>31||h<0||h>23||n<0||n>59||s<0||s>59)return {};
    SYSTEMTIME t{WORD(y),WORD(m),0,WORD(d),WORD(h),WORD(n),WORD(s),0},local{},now{};
    if(!SystemTimeToTzSpecificLocalTime(nullptr,&t,&local))return {};
    GetLocalTime(&now);
    wchar_t buf[40];
    if(now.wYear==local.wYear && now.wMonth==local.wMonth && now.wDay==local.wDay)
        swprintf_s(buf,L"今天 %02d:%02d",local.wHour,local.wMinute);
    else swprintf_s(buf,L"%d月%d日 %02d:%02d",local.wMonth,local.wDay,local.wHour,local.wMinute);
    return buf;
}
inline Data decode(const JsonObject& root) {
    Data result;
    for(auto group:root.GetNamedObject(L"response").GetNamedArray(L"groups")){
        auto obj=group.GetObject();
        Group row;
        row.name=wstring(obj.GetNamedString(L"displayName",L""));
        if(row.name==L"Gemini Models")row.name=L"Gemini";
        else if(row.name==L"Claude and GPT models")row.name=L"Claude / GPT";
        else continue;
        if(std::any_of(result.begin(),result.end(),[&](const Group& v){return v.name==row.name;}))return {};
        for(auto b:obj.GetNamedArray(L"buckets")){
            auto item=b.GetObject();
            auto period=item.GetNamedString(L"window",L"");
            auto fraction=item.GetNamedNumber(L"remainingFraction",-1);
            if(!std::isfinite(fraction)||fraction<0||fraction>1)continue;
            Bucket value{fraction,localReset(wstring(item.GetNamedString(L"resetTime",L"")))};
            if(period==L"5h")row.shortTerm=value;
            if(period==L"weekly")row.week=value;
        }
        if(row.week.remaining>=0 || row.shortTerm.remaining>=0)result.push_back(std::move(row));
    }
    return result;
}
inline wstring percentage(double n){
    if(n<0)return L"—";
    if(n==1)return L"100%";
    if(n==0)return L"0%";
    if(n<0.01)return L"<1%";
    if(n>0.99)return L">99%";
    return std::to_wstring(std::lround(n*100))+L"%";
}

inline wstring desktopAccount(const Paths& p){
    auto store=parse(readFile(p.roaming/L"Antigravity/app_storage.json"));
    wstring name(store.GetNamedString(L"agy.onboarding.lastLoginUsername",L""));
    if(name.size()>320 || name.find(L'@')==wstring::npos || name.find_first_of(L"\r\n \t")!=wstring::npos)return {};
    for(auto& c:name)c=wchar_t(towlower(c));
    return name;
}
struct Result{
    Data rows;
    bool mismatch=false;
    ULONGLONG queryMs=0;
};
inline Result fetchDesktop(const Paths& p,DWORD desktopPid,const wstring& expected,bool refresh)noexcept{
    try{
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        struct Apartment{~Apartment(){winrt::uninit_apartment();}} apartment;
        desktop::Channel channel;
        channel.open(p,desktopPid);
        channel.checkAccount(expected);
        const auto start=GetTickCount64();
        auto response=channel.request(desktop::Channel::Method::Quota,refresh);
        auto elapsed=GetTickCount64()-start;
        auto data=decode(response);
        channel.checkAccount(expected);
        return {std::move(data),false,elapsed};
    }catch(const desktop::IdentityChanged&){return {{},true,0};}
    catch(...){return {};}
}
struct Usage {
    enum Phase {Idle,Loading};
    Phase phase=Idle;
    Data rows;
    DWORD desktopPid=0;
    std::future<Result> pending;
    wstring account,error;
    ULONGLONG attempt=0,queryMs=0;
    bool forced=false;
    explicit Usage(DWORD pid=0):desktopPid(pid){}
    bool busy()const{return phase!=Idle;}
    void discard()noexcept{
        rows.clear();account.clear();
    }
    void fail(const wstring& msg){
        phase=Idle;discard();error=msg;attempt=GetTickCount64();
    }
    void begin(const Paths& p,bool force=false){
        wstring name;
        try{name=desktopAccount(p);}catch(...){}
        if(name!=account)discard();
        if(busy())return;
        if(name.empty()){fail(L"请先登录 AGY 桌面端");return;}
        rows.clear();account=name;error.clear();attempt=GetTickCount64();forced=force;
        try{
            pending=std::async(std::launch::async,fetchDesktop,p,desktopPid,name,force);
            phase=Loading;
        }catch(...){fail(L"桌面端查询失败");}
    }
    bool tick(const Paths& p){
        if(!busy())return false;
        try{
            if(pending.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready)return false;
            auto result=pending.get();phase=Idle;
            if(result.mismatch||account.empty()||desktopAccount(p)!=account){
                fail(L"账号已切换，请重新查询");return true;
            }
            if(result.rows.empty()){fail(L"未查到桌面端额度");return true;}
            rows=std::move(result.rows);queryMs=result.queryMs;
        }catch(...){fail(L"桌面端查询失败");}
        return true;
    }
};
}
