#pragma once
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Json.h>
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <array>
#include <map>
#include <random>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace winrt::Windows::Data::Json;
using winrt::hstring;
using winrt::to_string;
using winrt::to_hstring;
using std::wstring;
using std::string;
using std::vector;
using namespace std::string_literals;

struct Paths {
    fs::path local, roaming, home;
    fs::path dir = local/L"GeminiChan";
    fs::path plugin = home/L".gemini/config/plugins/gemini-chan-theme";
    fs::path state = plugin/L".state/gallery_state.json";
    fs::path theme(const wstring& mode) const {return plugin/L"themes"/(L"01-gacha-"+mode+L".json");}
};
inline void logLine(const Paths& p,const string& msg) noexcept {
    try {
        auto file=p.dir/L"events.log";
        if(fs::exists(file) && fs::file_size(file)>65536) {
            MoveFileExW(file.c_str(),(p.dir/L"previous.log").c_str(),MOVEFILE_REPLACE_EXISTING);
        }
        SYSTEMTIME t;GetLocalTime(&t);
        char stamp[64];
        sprintf_s(stamp,"%04u-%02u-%02u %02u:%02u:%02u.%03u ",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds);
        std::ofstream(file,std::ios::app)<<stamp<<msg<<'\n';
    } catch(...) {}
}
inline string readFile(const fs::path& file) {
    if(fs::file_size(file)>16*1024*1024) throw std::runtime_error("file size");
    std::ifstream in(file,std::ios::binary);
    if(!in)throw std::runtime_error("open");
    string data((std::istreambuf_iterator<char>(in)),{});
    if(data.compare(0,3,"\xef\xbb\xbf")==0)data.erase(0,3);
    return data;
}
inline JsonObject parse(const string& bytes) { return JsonObject::Parse(to_hstring(bytes)); }
inline string encode(const JsonObject& obj) {return to_string(obj.Stringify())+"\n";}

// Stage every file before publishing. Preserve the originals if publication fails.
struct Change {
    fs::path path;
    string before, after;
    fs::path temp() const {return path.wstring()+L".geminichan.tmp";}
    void stage(const string& bytes) const {
        auto f=temp();
        HANDLE h=CreateFileW(f.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(h==INVALID_HANDLE_VALUE)throw std::runtime_error("stage");
        DWORD n=0;
        BOOL ok=WriteFile(h,bytes.data(),DWORD(bytes.size()),&n,nullptr);
        CloseHandle(h);
        if(!ok || n!=bytes.size()){DeleteFileW(f.c_str());throw std::runtime_error("write");}
    }
    void publish() const {
        for(int i=0;i<5;i++) {
            if(MoveFileExW(temp().c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING))return;
            Sleep(25);
        }
        throw std::runtime_error("replace");
    }
};
inline void commit(const vector<Change>& changes){
    size_t ready=0,done=0;
    try {
        for(auto& c:changes){c.stage(c.after);++ready;}
        for(auto& c:changes){
            if(readFile(c.path)!=c.before)throw std::runtime_error("concurrent edit");
            c.publish();++done;
        }
    }catch(...){
        for(size_t i=done;i<ready;++i)DeleteFileW(changes[i].temp().c_str());
        while(done){
            auto& c=changes[--done];
            try{ if(readFile(c.path)==c.after){c.stage(c.before);c.publish();} }catch(...){}
        }
        throw;
    }
}

inline std::pair<wstring,wstring> selectedPreset(const Paths& p) {
    auto settings=parse(readFile(p.home/L".gemini/config/config.json")).GetNamedObject(L"userSettings");
    auto mode=settings.GetNamedString(L"themeMode",L"");
    bool dark=mode==L"THEME_MODE_DARK";
    if(!dark && mode!=L"THEME_MODE_LIGHT") {
        DWORD light=1,size=sizeof(light);
        RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            L"AppsUseLightTheme",RRF_RT_REG_DWORD,nullptr,&light,&size);
        dark=!light;
    }
    auto store=parse(readFile(p.roaming/L"Antigravity/app_storage.json"));
    auto label=store.GetNamedString(dark?L"theme-preset-dark":L"theme-preset-light",L"");
    return {dark?L"dark":L"light",wstring(label)};
}
inline wstring activeMode(const Paths& p, const hstring& label) {
    auto [mode,current]=selectedPreset(p);
    return current==label?mode:L"";
}

#include "overlay.h"

inline bool validId(const wstring& id){
    return !id.empty() && id.size()<=64 && id.find_first_not_of(L"abcdefghijklmnopqrstuvwxyz0123456789-_")==wstring::npos;
}
inline JsonObject chatSurface(const JsonObject& theme){
    return theme.GetNamedObject(L"wallpapers").GetNamedObject(L"chat");
}
inline bool pairColumn(const Paths& p, const JsonObject& theme, const JsonObject& entry,
                       const wstring& id, const wstring& mode){
    auto wallpapers=theme.GetNamedObject(L"wallpapers");
    if(!entry.HasKey(L"chatColumn") || !wallpapers.HasKey(L"chatColumn"))return false;
    auto column=wallpapers.GetNamedObject(L"chatColumn");
    wstring path(entry.GetNamedString(L"chatColumn"));
    if(path!=L"assets/chat-column-"+id+L"-"+mode+L".svg" || !fs::is_regular_file(p.plugin/path))return false;
    wstring current(column.GetNamedString(L"src",L""));
    if(current.rfind(L"assets/chat-column-",0)!=0 && !overlay::managed(current,mode))return false;
    BOOL animate=FALSE;
    if(SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&animate,0) && animate){
        try{
            auto layer=overlay::prepare(p,p.plugin/path,id,mode);
            column.SetNamedValue(L"src",JsonValue::CreateStringValue(layer));
            return true;
        }catch(...){logLine(p,"overlay unavailable; using original column");}
    }
    column.SetNamedValue(L"src",entry.Lookup(L"chatColumn"));
    return false;
}
// Refresh generated assets before the first draw, including outfits not
// currently selected. Do not modify the original plugin illustrations.
inline void refreshColumns(const Paths& p){
    auto list=parse(readFile(p.plugin/L"assets/gallery/manifest.json")).GetNamedArray(L"outfits");
    for(auto value:list){
        auto outfit=value.GetObject();
        wstring id(outfit.GetNamedString(L"id"));
        if(!validId(id))continue;
        for(wstring mode:{L"light",L"dark"}){
            try{
                auto entry=outfit.GetNamedObject(mode);
                wstring src(entry.GetNamedString(L"chatColumn",L""));
                if(src==L"assets/chat-column-"+id+L"-"+mode+L".svg")
                    overlay::prepare(p,p.plugin/src,id,mode);
            }catch(...){logLine(p,"column refresh skipped");}
        }
    }
}
// Older builds may have left an interrupted transition or a mismatched
// decoration. Only repair known gallery references, without drawing again.
inline void syncExistingArt(const Paths& p){
    auto state=parse(readFile(p.state));
    wstring id(state.GetNamedString(L"last_id",L""));
    if(!validId(id))return;
    auto list=parse(readFile(p.plugin/L"assets/gallery/manifest.json")).GetNamedArray(L"outfits");
    vector<Change> changes;
    for(auto value:list){
        auto outfit=value.GetObject();
        if(wstring(outfit.GetNamedString(L"id"))!=id)continue;
        for(wstring mode:{L"light",L"dark"}){
            auto path=p.theme(mode);
            auto before=readFile(path);
            auto theme=parse(before);
            auto entry=outfit.GetNamedObject(mode);
            auto surface=chatSurface(theme);
            wstring src(surface.GetNamedString(L"src"));
            wstring file=L"assets/gallery/"+id+L"-"+mode+L".webp";
            if(src!=file && src.rfind(L"assets/geminichan-fade-"+mode,0)!=0)continue;
            if(wstring(entry.GetNamedString(L"animated"))!=file || !fs::is_regular_file(p.plugin/file))continue;
            auto original=encode(theme);
            surface.SetNamedValue(L"src",entry.Lookup(L"animated"));
            pairColumn(p,theme,entry,id,mode);
            auto paired=encode(theme);
            if(original!=paired)changes.push_back({path,before,paired});
        }
        if(!changes.empty())commit(changes);
        return;
    }
}
inline std::mt19937& galleryRandom(){
    static std::mt19937 rng(std::random_device{}());
    return rng;
}
inline string draw(const Paths& p, std::mt19937& rng=galleryRandom()){
    auto darkLabel=parse(readFile(p.theme(L"dark"))).GetNamedString(L"label");
    auto active=activeMode(p,darkLabel);
    if(active.empty())return "fixed preset";
    std::map<wstring,JsonObject> choices;
    auto list=parse(readFile(p.plugin/L"assets/gallery/manifest.json")).GetNamedArray(L"outfits");
    for(auto item:list){
        auto entry=item.GetObject();
        wstring id(entry.GetNamedString(L"id"));
        if(!validId(id))continue;
        bool ok=true;
        for(auto mode:{L"dark",L"light"}){
            wstring asset(entry.GetNamedObject(mode).GetNamedString(L"animated"));
            if(asset!=L"assets/gallery/"+id+L"-"+mode+L".webp" || !fs::is_regular_file(p.plugin/asset))ok=false;
        }
        if(ok)choices.emplace(id,entry);
    }
    if(choices.size()<2)throw std::runtime_error("missing gallery");
    string raw=readFile(p.state);
    auto state=parse(raw);
    wstring last(state.GetNamedString(L"last_id",L""));
    // Prefer the displayed preset if it was edited independently of our state.
    auto src=chatSurface(parse(readFile(p.theme(active)))).GetNamedString(L"src");
    for(auto& pair:choices)
        if(pair.second.GetNamedObject(active).GetNamedString(L"animated")==src)last=pair.first;
    vector<wstring> pool;
    for(auto& pair:choices)if(pair.first!=last)pool.push_back(pair.first);
    auto id=pool[std::uniform_int_distribution<size_t>(0,pool.size()-1)(rng)];
    auto chosen=choices.at(id);
    bool fading=false;
    vector<Change> files;
    state.SetNamedValue(L"last_id",chosen.Lookup(L"id"));
    state.SetNamedValue(L"last_name",chosen.Lookup(L"name"));
    // Preserve compatibility with the plugin's optional SessionStart script.
    state.SetNamedValue(L"bag",JsonArray{});
    files.push_back({p.state,raw,encode(state)});
    // Publish the visible preset first. If the client rescans on the second
    // write, it will already find the new URL for the current mode.
    for(auto mode:active==L"dark"?std::array{L"dark",L"light"}:std::array{L"light",L"dark"}){
        auto path=p.theme(mode);
        auto before=readFile(path);
        auto theme=parse(before);
        auto entry=chosen.GetNamedObject(mode);
        if(theme.GetNamedString(L"label")!=darkLabel || theme.GetNamedString(L"mode")!=mode)throw std::runtime_error("unexpected preset");
        if(active==mode && chatSurface(theme).GetNamedString(L"src")!=src)throw std::runtime_error("changed preset");
        chatSurface(theme).SetNamedValue(L"src",entry.Lookup(L"animated"));
        if(pairColumn(p,theme,entry,id,mode) && active==mode)fading=true;
        auto colors=theme.GetNamedObject(L"seeds");
        for(auto kv:entry.GetNamedObject(L"seeds"))colors.SetNamedValue(kv.Key(),kv.Value());
        files.push_back({path,before,encode(theme)});
    }
    commit(files);
    return "draw "+to_string(hstring(id))+(fading?" random single-load reveal":" random single-load");
}
