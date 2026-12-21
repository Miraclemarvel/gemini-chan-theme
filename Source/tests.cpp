#define GEMINICHAN_TEST
#include "main.cpp"
#include <set>
#include <cassert>
#include "quota_tests.h"

int main(int argc,char** argv){
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    _set_error_mode(_OUT_TO_STDERR);
    winrt::init_apartment();
    assert(fs::exists(L"tests.exe"));
    Paths p{fs::current_path(),fs::current_path(),fs::current_path()};
    if(argc>1&&string(argv[1])=="--window"){
        quota::Gdi gdi;
        quota::Popup popup(p);
        return popup.probe()?0:2;
    }
    quota::testQuota(p,argc==2 && string(argv[1])=="--live-quota");
    auto config=p.home/L".gemini/config/config.json";
    auto store=p.roaming/L"Antigravity/app_storage.json";
    auto label=parse(readFile(p.theme(L"dark"))).GetNamedString(L"label");
    const wstring routeId=L"12345678-1234-abcd-80ad-1234567890ab";
    assert(conversation(L"http://127.0.0.1:12345/c/"+routeId+L"?project=x")==routeId);
    assert(conversation(L"http://localhost:12345/c/"+routeId)==routeId);
    assert(conversation(L"http://localhost:12345/c/short").empty());
    assert(conversation(L"http://localhost:12345/?project="+routeId).empty());
    assert(conversation(L"https://example.org/c/"+routeId).empty());
    assert(conversation(L"data:text/html,loading").empty());

    std::ofstream(config)<<R"({"userSettings":{"themeMode":"THEME_MODE_DARK"}})";
    JsonObject prefs;
    prefs.SetNamedValue(L"theme-preset-dark",JsonValue::CreateStringValue(L"Fixed"));
    prefs.SetNamedValue(L"theme-preset-light",JsonValue::CreateStringValue(label));
    std::ofstream(store)<<encode(prefs);
    auto first=readFile(p.state), dark=readFile(p.theme(L"dark")), light=readFile(p.theme(L"light"));
    assert(draw(p)=="fixed preset" && readFile(p.state)==first);
    assert(readFile(p.theme(L"dark"))==dark && readFile(p.theme(L"light"))==light);
    refreshColumns(p);
    assert(readFile(p.state)==first && readFile(p.theme(L"light"))==light);
    assert(overlay::managed(L"assets/geminichan-reveal-maid-dark.svg",L"dark"));
    // Concurrent edit after staging must not corrupt previously committed files.
    bool failed=false;
    try{commit({{p.theme(L"dark"),dark,"test"},{p.theme(L"light"),"outdated","test"}});}
    catch(...){failed=true;}
    assert(failed && readFile(p.theme(L"dark"))==dark && readFile(p.theme(L"light"))==light);
    std::mt19937 rng(1729);
    auto initial=parse(light).GetNamedObject(L"wallpapers").GetNamedObject(L"chat").GetNamedString(L"src");
    auto last=fs::path(wstring(initial)).stem().wstring();
    last.resize(last.rfind(L"-light"));
    std::ofstream(p.state)<<R"({"last_id":"wrong","bag":["original","maid"]})";
    std::set<wstring> seen;
    std::set<std::pair<wstring,wstring>> transitions;
    std::set<wstring> urls;
    BOOL animate=FALSE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&animate,0);
    wstring prior;
    bool shortReturn=false;
    for(int cycle=0;cycle<20;cycle++){
        if(cycle==0)std::ofstream(config)<<R"({"userSettings":{"themeMode":"THEME_MODE_LIGHT"}})";
        if(cycle==10){
            prefs.SetNamedValue(L"theme-preset-dark",JsonValue::CreateStringValue(label));
            std::ofstream(store)<<encode(prefs);
            std::ofstream(config)<<R"({"userSettings":{"themeMode":"THEME_MODE_DARK"}})";
        }
        for(unsigned n=0;n<5;++n){
            assert(draw(p,rng).find("draw ")==0);
            auto state=parse(readFile(p.state));
            assert(state.GetNamedArray(L"bag").Size()==0);
            auto current=wstring(state.GetNamedString(L"last_id"));
            auto outfit=quota::currentOutfit(p);
            assert(outfit.id==current&&outfit.mode==(cycle<10?L"light":L"dark"));
            assert(current!=last);
            seen.insert(current);
            transitions.emplace(last,current);
            if(current==prior)shortReturn=true;
            prior=last;
            last=current;
            for(auto mode:{L"dark",L"light"}){
                auto theme=parse(readFile(p.theme(mode)));
                auto path=theme.GetNamedObject(L"wallpapers").GetNamedObject(L"chat").GetNamedString(L"src");
                assert(wstring(path)==L"assets/gallery/"+current+L"-"+mode+L".webp");
                auto column=theme.GetNamedObject(L"wallpapers").GetNamedObject(L"chatColumn");
                wstring url(column.GetNamedString(L"src"));
                if(animate){
                    assert(overlay::managed(url,mode) && url==overlay::pathFor(current,mode));
                    urls.insert(url);
                    auto xml=overlay::readSvg(p.plugin/url);
                    assert(xml.size()<=overlay::limit && xml.find("image/webp")==string::npos);
                    auto native=overlay::readSvg(p.plugin/(L"assets/chat-column-"+current+L"-"+mode+L".svg"));
                    assert(xml.find(native.substr(native.find('>')+1))!=string::npos);
                }else assert(url==L"assets/chat-column-"+current+L"-"+mode+L".svg");
            }
        }
    }
    assert(seen.size()==5 && transitions.size()>=16 && shortReturn);
    auto stamp=fs::last_write_time(p.theme(L"dark"));
    Sleep(620);
    assert(stamp==fs::last_write_time(p.theme(L"dark")));
    size_t retained=0;
    for(auto& name:urls)if(fs::exists(p.plugin/name))++retained;
    assert(retained==(animate?10u:0u));
    for(wstring mode:{L"light",L"dark"})for(auto& old:seen)for(auto& next:seen)if(old!=next){
        auto col=p.plugin/(L"assets/chat-column-"+next+L"-"+mode+L".svg");
        auto result=overlay::compose(col,next,mode);
        assert(result==overlay::readSvg(p.plugin/overlay::pathFor(next,mode)));
        assert(result.find("g:has(> .chibi-peek){animation:gcArrival")!=string::npos);
        assert(result.find(".chibi-peek > image")==string::npos);
        assert(result.size()+32<overlay::limit);
        std::ofstream(fs::path(L"preview-"+mode+L"-"+old+L"-"+next+L".svg"),std::ios::binary)<<result;
    }
    syncExistingArt(p);
    // A startup repair only applies to an interrupted transition and does
    // not roll again, change fixed presets or schedule a delayed write.
    auto saved=readFile(p.state);
    auto stable=readFile(p.theme(L"light"));
    auto broken=parse(stable);
    chatSurface(broken).SetNamedValue(L"src",JsonValue::CreateStringValue(L"assets/geminichan-fade-light-1234.webp"));
    std::ofstream(p.theme(L"light"),std::ios::binary)<<encode(broken);
    syncExistingArt(p);
    assert(readFile(p.state)==saved && readFile(p.theme(L"light"))==stable);
    auto firstWrite=fs::last_write_time(p.theme(L"light"));
    syncExistingArt(p);
    Sleep(600);
    assert(fs::last_write_time(p.theme(L"light"))==firstWrite);
    assert(readFile(p.theme(L"light"))==stable);
    auto check=parse(stable);
    check.GetNamedObject(L"wallpapers").GetNamedObject(L"chatColumn").SetNamedValue(L"src",JsonValue::CreateStringValue(L"assets/custom.svg"));
    std::ofstream(p.theme(L"light"),std::ios::binary)<<encode(check);
    std::ofstream(config)<<R"({"userSettings":{"themeMode":"THEME_MODE_LIGHT"}})";
    draw(p,rng);
    assert(parse(readFile(p.theme(L"light"))).GetNamedObject(L"wallpapers").GetNamedObject(L"chatColumn").GetNamedString(L"src")==L"assets/custom.svg");
}
