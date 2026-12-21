#pragma once
#include "hand.h"
#ifdef GEMINICHAN_TEST
#include <dwmapi.h>
#pragma comment(lib,"dwmapi.lib")
#endif
namespace quota {
struct Placement {
    POINT pos;
    SIZE size;
    double scale;
    float tail;
    bool below;
};
inline Placement place(const RECT& work,Hit hit,double dpi){
    double scale=std::min({dpi,double(work.right-work.left)/width,double(work.bottom-work.top)/height});
    int w=int(std::ceil(width*scale)),h=int(std::ceil(height*scale));
    int left=std::clamp(hit.x-int(w*.73),int(work.left),int(work.right)-w);
    int offset=int(47*hit.scale);
    int top=hit.y-offset-h;
    bool below=top<work.top && hit.y+offset+h<=work.bottom;
    if(below)top=hit.y+offset;
    top=std::clamp(top,int(work.top),int(work.bottom)-h);
    float tail=std::clamp(float((hit.x-left)/scale),46.f,width-46.f);
    return {{left,top},{w,h},scale,tail,below};
}
class Popup {
    const Paths& paths;
    Usage usage;
    Page page=Page::Gemini;
    HWND window=nullptr,owner=nullptr;
    RECT bounds{};
    Outfit look;
    Hit hit;
    Face face;
    Hand hand;
    bool handChecked=false;
    bool visible=false,down=false;
    ULONGLONG until=0,nextRead=0,opened=0,verifyAt=0,loadingAt=0;
    std::unique_ptr<Surface> front;
    static LRESULT CALLBACK handle(HWND h,UINT message,WPARAM w,LPARAM l)noexcept{
        if(message==WM_NCCREATE){
            auto cs=reinterpret_cast<CREATESTRUCTW*>(l);
            SetWindowLongPtrW(h,GWLP_USERDATA,LONG_PTR(cs->lpCreateParams));
        }
        auto self=reinterpret_cast<Popup*>(GetWindowLongPtrW(h,GWLP_USERDATA));
        if(message==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
        if(message==WM_ERASEBKGND)return 1;
        if(self&&(message==WM_LBUTTONUP||message==WM_RBUTTONUP)){
            try{
                if(message==WM_RBUTTONUP)self->refresh();
                else self->advance();
            }catch(...){self->hide();}
            return 0;
        }
        return DefWindowProcW(h,message,w,l);
    }
    void advance(){
        if(!visible)return;
        if(page==Page::Claude){hide("cycle");return;}
        page=Page::Claude;
        paint();
        if(visible)logLine(paths,"quota page claude");
    }
    void refresh(){
        if(visible&&!usage.busy()&&(!usage.forced||GetTickCount64()-usage.attempt>=2500)){
            usage.begin(paths,true);nextRead=0;
            logLine(paths,"quota refresh");paint();
        }
    }
    void create(){
        if(window)return;
        WNDCLASSW wc{};
        wc.lpfnWndProc=handle;wc.hInstance=GetModuleHandleW(nullptr);
        wc.lpszClassName=L"GeminiChan.Quota.Bubble";
        wc.hCursor=LoadCursorW(nullptr,IDC_HAND);
        if(!RegisterClassW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)throw std::runtime_error("register");
        window=CreateWindowExW(WS_EX_TOPMOST|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW|WS_EX_LAYERED,
            wc.lpszClassName,L"小基米 · 剩余额度",WS_POPUP,0,0,0,0,nullptr,nullptr,wc.hInstance,this);
        if(!window)throw std::runtime_error("popup");
    }
    void paint(){
        loadingAt=0;
#ifdef GEMINICHAN_TEST
        if(!owner){present(GetDpiForSystem()/96.);return;}
#endif
        if(!owner||GetForegroundWindow()!=owner){hide();return;}
        present(GetDpiForWindow(owner)/96.);
    }
    void present(double dpi){
        create();
        MONITORINFO info{};info.cbSize=sizeof(info);
        if(!GetMonitorInfoW(MonitorFromPoint({hit.x,hit.y},MONITOR_DEFAULTTONEAREST),&info))throw std::runtime_error("monitor");
        auto pos=place(info.rcWork,hit,dpi);
        auto next=std::make_unique<Surface>(pos.size.cx,pos.size.cy);
        render(*next,usage,look,pos.scale,pos.tail,pos.below,page);
        POINT origin{};BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
        if(!UpdateLayeredWindow(window,nullptr,&pos.pos,&pos.size,next->dc,&origin,0,&blend,ULW_ALPHA))
            throw std::runtime_error("layer");
        front=std::move(next);
        if(owner&&GetForegroundWindow()!=owner){hide();return;}
        if(!visible)opened=GetTickCount64();
        visible=true;
        if(!SetWindowPos(window,HWND_TOPMOST,pos.pos.x,pos.pos.y,pos.size.cx,pos.size.cy,SWP_NOACTIVATE|SWP_SHOWWINDOW))
            throw std::runtime_error("position");
        if(!IsWindowVisible(window))ShowWindow(window,SW_SHOWNOACTIVATE);
        // A first show can consume the topmost transition. Assert it once
        // more after showing, without activating the bubble or moving AGY.
        if(!SetWindowPos(window,HWND_TOPMOST,0,0,0,0,SWP_NOSIZE|SWP_NOMOVE|SWP_NOACTIVATE|SWP_NOOWNERZORDER))
            throw std::runtime_error("topmost");
        verifyAt=GetTickCount64()+180;
        until=usage.busy()?0:GetTickCount64()+16000;
    }
    void verify(){
        verifyAt=0;
        RECT rect{};
        bool sized=GetWindowRect(window,&rect) && front && rect.right-rect.left==front->w && rect.bottom-rect.top==front->h;
        POINT center{(rect.left+rect.right)/2,(rect.top+rect.bottom)/2};
        bool top=WindowFromPoint(center)==window;
        if(!top && GetForegroundWindow()==owner && !(GetWindowLongPtrW(window,GWL_EXSTYLE)&WS_EX_TOPMOST)){
            SetWindowPos(window,HWND_TOPMOST,0,0,0,0,SWP_NOSIZE|SWP_NOMOVE|SWP_NOACTIVATE|SWP_NOOWNERZORDER);
            top=WindowFromPoint(center)==window;
        }
        logLine(paths,string("quota window ")+(IsWindowVisible(window)?"shown":"hidden")+
            (sized?" sized":" bad-size")+(top?" on-top":" obscured"));
    }
    Hit locate(HWND target,POINT pt,RECT& area,bool hover){
        if(!GetWindowRect(target,&area)||!PtInRect(&area,pt))return {};
        double dpi=GetDpiForWindow(target)/96.;
        if(dpi<=0||pt.y<area.top+(area.bottom-area.top)/3)return {};
        if(hover&&area.bottom-pt.y>460*dpi)return {};
        if(GetAncestor(WindowFromPoint(pt),GA_ROOT)!=target)return {};
        auto current=currentOutfit(paths);
        if(!current)return {};
        if(look.id!=current.id||look.mode!=current.mode){
            auto image=Face::decode(paths,current);
            face.load(*image);look=current;
        }
        return face.atPointer(target,pt,dpi);
    }
    void hover(HWND target,POINT pt,ULONGLONG now){
        if(hand.hit){
            if(hand.valid(target,pt,face)){
                if(!handChecked){
                    CURSORINFO info{};info.cbSize=sizeof(info);
                    if(GetCursorInfo(&info)&&info.flags==CURSOR_SHOWING&&info.hCursor==LoadCursorW(nullptr,IDC_HAND)){
                        logLine(paths,"avatar hand cursor verified");handChecked=true;
                    }
                }
                return;
            }
            hand.clear();
        }
        if(!hand.settled(pt,now))return;
        RECT r{};
        Hit found;
        if(visible){
            if(owner!=target||!face.contains(hit,pt))return;
            r=bounds;found=hit;
        }else found=locate(target,pt,r,true);
        if(found)hand.show(target,r,face,found);
    }
    void click(HWND target,POINT pt){
        auto under=GetAncestor(WindowFromPoint(pt),GA_ROOT);
        bool onHand=hand.owns(under)&&hand.valid(target,pt,face);
        if(visible){
            if(window&&under==window)return;
            if(onHand||(under==owner&&face.contains(hit,pt)))advance();
            else hide("outside");
            return;
        }
        Hit match;
        if(onHand){
            if(GetWindowRect(target,&bounds))match=hand.hit;
        }else{
            hand.clear();
            match=locate(target,pt,bounds,false);
        }
        if(!match)return;
        owner=target;hit=match;page=Page::Gemini;
        usage.begin(paths);nextRead=0;
        // Fast local reads should paint the result directly, with no loading flash.
        if(usage.busy()){
            visible=true;opened=GetTickCount64();until=verifyAt=0;loadingAt=opened+90;
        }else paint();
        if(visible)logLine(paths,"quota opened gemini "+to_string(look.id)+" "+to_string(look.mode)+
            (usage.busy()?" desktop":" unavailable"));
    }
public:
#ifdef GEMINICHAN_TEST
    bool probe(){
        auto now=GetTickCount64();
        for(auto delta:{0,300000,600000,3600000})step(HWND_MESSAGE,false,now+delta);
        if(usage.busy()||usage.attempt||usage.pending.valid())return false;
        printf("PASS: no startup or timer request\n");
        RECT work{};
        SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
        look={L"original",L"light"};
        hit={int(work.right)-130,int(work.bottom)-110,1};
        auto bmp=Face::decode(paths,look);
        face.load(*bmp);
        bool handOK=hand.probe(face,hit,work);
        printf("native avatar: hand cursor, alpha hit, transparent corner, hide=%d\n",handOK);
        usage.rows={{L"Gemini",{.7,L""},{.2,L""}},{L"Claude / GPT",{.9,L""},{1,L""}}};
        paint();
        auto started=GetTickCount64();
        do{
            MSG msg;
            while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageW(&msg);}
            Sleep(15);
        }while(GetTickCount64()-started<450);
        RECT rect{};GetWindowRect(window,&rect);
        POINT center{(rect.left+rect.right)/2,(rect.top+rect.bottom)/2};
        auto focus=WindowFromPoint(center);
        int rank=0;
        for(auto prev=GetWindow(window,GW_HWNDPREV);prev;prev=GetWindow(prev,GW_HWNDPREV))if(IsWindowVisible(prev))++rank;
        printf("native z-order=%d overlay-hit=%d on-workarea=%d ex-topmost=%d\n",rank,focus==window,PtInRect(&work,center),!!(GetWindowLongPtrW(window,GWL_EXSTYLE)&WS_EX_TOPMOST));
        DWORD cloaked=0;
        DwmGetWindowAttribute(window,DWMWA_CLOAKED,&cloaked,sizeof(cloaked));
        int i=front->h/2*front->w+front->w/2;
        printf("native bubble: visible=%d top=%d cloaked=%lu alpha=%lu source=%06lx dc=%06lx size=%ldx%ld hit=%lld ex=%llx\n",
            !!IsWindowVisible(window),focus==window,cloaked,front->pixels[i]>>24,front->pixels[i]&0xffffff,
            GetPixel(front->dc,front->w/2,front->h/2),rect.right-rect.left,rect.bottom-rect.top,
            SendMessageW(window,WM_NCHITTEST,0,MAKELPARAM(center.x,center.y)),GetWindowLongPtrW(window,GWL_EXSTYLE));
        bool pass=handOK&&focus==window&&IsWindowVisible(window)&&!cloaked&&page==Page::Gemini;
        advance();
        pass=pass&&visible&&page==Page::Claude&&IsWindowVisible(window)&&WindowFromPoint(center)==window;
        advance();
        pass=pass&&!visible&&!IsWindowVisible(window)&&usage.rows.empty();
        page=Page::Gemini;
        usage.rows.clear();usage.phase=Usage::Loading;
        paint();
        advance();
        pass=pass&&visible&&page==Page::Claude&&usage.phase==Usage::Loading;
        advance();
        pass=pass&&!visible&&!IsWindowVisible(window);
        if(pass)printf("PASS: Gemini -> Claude/GPT -> hidden, cached and pending\n");
        return pass;
    }
#endif
    explicit Popup(const Paths& p,DWORD desktopPid=0):paths(p),usage(desktopPid){}
    Popup(const Popup&)=delete;
    ~Popup(){if(window)DestroyWindow(window);}
    void reset(){hand.clear();hide("page");}
    void hide(const char* reason="dismissed")noexcept{
        if(visible){
            if(window)ShowWindow(window,SW_HIDE);
            try{logLine(paths,string("quota closed ")+reason+" after "+std::to_string(GetTickCount64()-opened)+"ms");}catch(...){}
        }
        front.reset();
        visible=false;owner=nullptr;loadingAt=0;
        if(!usage.busy())usage.discard();
    }
    ULONGLONG step(HWND target,bool chat,ULONGLONG now)noexcept{
        try{
            bool active=chat && target && GetForegroundWindow()==target && !IsIconic(target);
            if(visible){
                RECT rect{};
                if(!chat)hide("page");
                else if(!active||target!=owner)hide("focus");
                else if(until&&now>=until)hide("timeout");
                else if(!GetWindowRect(owner,&rect)||!EqualRect(&rect,&bounds))hide("moved");
                else if(verifyAt&&now>=verifyAt)verify();
            }
            if(active){
                bool pressed=(GetAsyncKeyState(VK_LBUTTON)&0x8000)!=0;
                POINT pt{};
                if(pressed&&!down){
                    down=true;
                    if(GetCursorPos(&pt))click(target,pt);
                }else if(!pressed&&GetCursorPos(&pt)){
                    if((GetAsyncKeyState(VK_RBUTTON)|GetAsyncKeyState(VK_MBUTTON))&0x8000)hand.clear();
                    else hover(target,pt,now);
                }
                down=pressed;
            }else{down=false;hand.clear();}
            if(usage.busy()&&now>=nextRead){
                nextRead=now+15;
                if(usage.tick(paths)){
                    logLine(paths,usage.rows.empty()?"desktop quota unavailable":
                        "desktop quota ready groups="+std::to_string(usage.rows.size())+
                        (usage.forced?" refresh_ms=":" read_ms=")+std::to_string(usage.queryMs)+
                        " total_ms="+std::to_string(GetTickCount64()-usage.attempt));
                    if(visible)paint();else usage.discard();
                }
            }
            if(visible&&loadingAt&&now>=loadingAt)paint();
            return now+(active?16:usage.busy()?80:350);
        }catch(...){
            hand.clear();hide();logLine(paths,"quota popup skipped");
            return now+300;
        }
    }
};
}
