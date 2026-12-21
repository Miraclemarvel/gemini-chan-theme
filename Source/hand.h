#pragma once
namespace quota {
// An almost transparent, non-activating window shaped by the artwork's alpha.
// Only this window owns a hand cursor. No global cursor replacement or hooks.
class Hand {
    HWND layer=nullptr,target=nullptr;
    RECT area{};
    POINT resting{};
    ULONGLONG due=0,earliest=0;
    bool tracked=false;
    static LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM w,LPARAM l){
        if(msg==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
        if(msg==WM_ERASEBKGND)return 1;
        if(msg==WM_SETCURSOR&&LOWORD(l)==HTCLIENT){
            SetCursor(LoadCursorW(nullptr,IDC_HAND));return TRUE;
        }
        return DefWindowProcW(h,msg,w,l);
    }
    void create(){
        if(layer)return;
        WNDCLASSW wc{};
        wc.lpfnWndProc=proc;wc.hInstance=GetModuleHandleW(nullptr);
        wc.lpszClassName=L"GeminiChan.Avatar.Hand";
        wc.hCursor=LoadCursorW(nullptr,IDC_HAND);
        if(!RegisterClassW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)throw std::runtime_error("hand class");
        layer=CreateWindowExW(WS_EX_TOPMOST|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW|WS_EX_LAYERED,
            wc.lpszClassName,L"",WS_POPUP,0,0,0,0,nullptr,nullptr,wc.hInstance,nullptr);
        if(!layer)throw std::runtime_error("hand layer");
    }
public:
    Hit hit;
    Hand()=default;
    Hand(const Hand&)=delete;
    ~Hand(){if(layer)DestroyWindow(layer);}
    bool owns(HWND h)const{return layer&&h==layer;}
    bool valid(HWND h,POINT pt,const Face& face)const{
        RECT r{};
        return hit&&h==target&&face.contains(hit,pt)&&GetWindowRect(h,&r)&&EqualRect(&r,&area)
            &&WindowFromPoint(pt)==layer;
    }
    void clear()noexcept{
        if(hit&&layer)ShowWindow(layer,SW_HIDE);
        hit={};target=nullptr;tracked=false;due=0;
    }
    // Wait for the pointer to settle. A miss is not retried until it moves.
    bool settled(POINT pt,ULONGLONG now){
        if(!tracked||abs(resting.x-pt.x)>3||abs(resting.y-pt.y)>3){
            resting=pt;tracked=true;due=now+55;return false;
        }
        if(!due||now<due||now<earliest)return false;
        due=0;earliest=now+140;return true;
    }
    static void mask(Surface& s,const Face& face,Hit center,POINT origin,const RECT& clip){
        for(int y=0;y<s.h;++y)for(int x=0;x<s.w;++x){
            POINT p{origin.x+x,origin.y+y};
            // Windows ignores zero-alpha pixels in layered-window hit tests.
            s.pixels[y*s.w+x]=PtInRect(&clip,p)&&face.contains(center,p)?0x01000000:0;
        }
    }
    bool show(HWND h,const RECT& r,const Face& face,Hit center){
        create();
        int dx=int(std::ceil(60*center.scale)),dy=int(std::ceil(53*center.scale));
        POINT origin{center.x-dx,center.y-dy},zero{};SIZE size{2*dx,2*dy};
        Surface s(size.cx,size.cy);
        mask(s,face,center,origin,r);
        BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
        if(!UpdateLayeredWindow(layer,nullptr,&origin,&size,s.dc,&zero,0,&blend,ULW_ALPHA))return false;
        if(h){
            POINT pt{};
            if(GetForegroundWindow()!=h||!GetCursorPos(&pt)||!face.contains(center,pt)||
                GetAncestor(WindowFromPoint(pt),GA_ROOT)!=h)return false;
        }
        target=h;hit=center;area=r;
        const UINT flags=SWP_NOACTIVATE|SWP_NOMOVE|SWP_NOSIZE|SWP_NOOWNERZORDER;
        if(!SetWindowPos(layer,HWND_TOPMOST,0,0,0,0,flags|SWP_SHOWWINDOW)
            ||!SetWindowPos(layer,HWND_TOPMOST,0,0,0,0,flags)){clear();return false;}
        if(h){
            POINT pt{};
            if(!GetCursorPos(&pt)||!valid(h,pt,face)){clear();return false;}
            SetCursor(LoadCursorW(nullptr,IDC_HAND));
        }
        return true;
    }
#ifdef GEMINICHAN_TEST
    bool probe(const Face& face,Hit center,const RECT& r){
        if(!show(nullptr,r,face,center))return false;
        const auto client=WindowFromPoint({center.x,center.y});
        const auto transparent=WindowFromPoint({center.x-59,center.y-52});
        bool ok=client==layer&&transparent!=layer&&IsWindowVisible(layer)&&
            HCURSOR(GetClassLongPtrW(layer,GCLP_HCURSOR))==LoadCursorW(nullptr,IDC_HAND);
        clear();
        return ok&&!IsWindowVisible(layer);
    }
#endif
};
}
