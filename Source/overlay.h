#pragma once
// Single-load reveal. Only the destination decoration and its own colour
// are present. A remount cannot replay a previously visited outfit.
namespace overlay {
constexpr size_t limit=512*1024;
inline const string marker="<!-- GeminiChan destination reveal -->";
inline void check(bool ok){if(!ok)throw std::runtime_error("incompatible overlay");}
inline wstring pathFor(const wstring& id,const wstring& mode){
    return L"assets/geminichan-reveal-v2-"+id+L"-"+mode+L".svg";
}
inline bool managed(const wstring& src,const wstring& mode){
    if(src.rfind(L"assets/geminichan-reveal-",0)==0){
        auto start=wstring(L"assets/geminichan-reveal-").size();
        auto end=src.rfind(L"-"+mode+L".svg");
        return end!=wstring::npos && end>start && end+mode.size()+5==src.size() &&
            src.substr(start,end-start).find_first_not_of(L"abcdefghijklmnopqrstuvwxyz0123456789-_")==wstring::npos;
    }
    auto prefix=L"assets/geminichan-overlay-"+mode+L"-";
    return src.size()==prefix.size()+36 && src.rfind(prefix,0)==0 &&
        src.compare(src.size()-4,4,L".svg")==0 &&
        src.substr(prefix.size(),32).find_first_not_of(L"0123456789abcdef")==wstring::npos;
}
inline string readSvg(const fs::path& path){
    check(!(GetFileAttributesW(path.c_str())&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY)));
    auto len=fs::file_size(path);
    check(len>0 && len<=limit);
    std::ifstream in(path,std::ios::binary);
    string xml(size_t(len),'\0');
    check(bool(in.read(xml.data(),std::streamsize(len))));
    return xml;
}
// Mean colour of each gallery opening frame at the chat pane's 76% opacity.
// Gradually lift contrast without a white or black full-screen scrim.
inline string tint(const wstring& id,const wstring& mode){
    static const std::map<wstring,std::array<string,2>> colors={
        {L"original",{"#dcd9ed","#32304c"}}, {L"jk",{"#d9dceb","#2f2c48"}},
        {L"maid",{"#eadfec","#31314a"}}, {L"fireworks",{"#d3d7ea","#2d2a46"}},
        {L"pajamas",{"#e9deeb","#3e364f"}}
    };
    auto it=colors.find(id);
    if(it==colors.end())return mode==L"light"?"#deddec":"#34304c";
    return it->second[mode==L"light"?0:1];
}
inline string compose(const fs::path& column,const wstring& id,const wstring& mode){
    string xml=readSvg(column);
    check(xml.find("<svg ")==0 && xml.find("</svg>")!=string::npos);
    check(xml.find("gcReveal")==string::npos && xml.find("<!DOCTYPE")==string::npos);
    auto at=xml.find('>');
    check(at!=string::npos && at<192);
    string color=tint(id,mode);
    string layer=marker+R"GC(
  <defs>
    <linearGradient id="gcReveal">
      <stop offset="0" stop-color=")GC"+color+R"GC(" stop-opacity="0"/>
      <stop offset=".12" stop-color=")GC"+color+R"GC("/>
      <stop offset=".88" stop-color=")GC"+color+R"GC("/>
      <stop offset="1" stop-color=")GC"+color+R"GC(" stop-opacity="0"/>
    </linearGradient>
    <style>
      @keyframes gcLift{from{opacity:.55}to{opacity:0}}
      @keyframes gcArrival{from{opacity:.12}to{opacity:1}}
      @media (prefers-reduced-motion:no-preference){
        .gcTint{animation:gcLift 355ms cubic-bezier(.26,.04,.32,1) both}
        /* Apply opacity outside the character. Its body and eyelids have
           separate native animation timelines that must remain untouched. */
        g:has(> .chibi-peek){animation:gcArrival 300ms ease-out both}
      }
    </style>
  </defs>
  <rect class="gcTint" width="100%" height="100%" opacity="0" fill="url(#gcReveal)" pointer-events="none"/>
)GC";
    check(xml.size()+layer.size()<=limit);
    xml.insert(at+1,layer);
    return xml;
}
inline wstring prepare(const Paths& p,const fs::path& col,const wstring& id,const wstring& mode){
    auto name=pathFor(id,mode);
    auto out=p.plugin/name;
    auto xml=compose(col,id,mode);
    check(!(GetFileAttributesW(out.parent_path().c_str())&FILE_ATTRIBUTE_REPARSE_POINT));
    if(fs::exists(out)){
        auto before=readSvg(out);
        if(before==xml)return name;
        check(before.find(marker)<256);
        commit({{out,before,xml}});
    }else{
        Change change{out,"",xml};
        change.stage(xml);
        if(!MoveFileW(change.temp().c_str(),out.c_str())){
            DeleteFileW(change.temp().c_str());
            throw std::runtime_error("reveal publish");
        }
    }
    return name;
}
}
