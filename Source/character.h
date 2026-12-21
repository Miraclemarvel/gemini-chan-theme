#pragma once
using std::min;
using std::max;
#include <gdiplus.h>
#include <wincrypt.h>
#include <shlwapi.h>
#include <windowsx.h>
#pragma comment(lib,"gdiplus.lib")
#pragma comment(lib,"gdi32.lib")
#pragma comment(lib,"crypt32.lib")
#pragma comment(lib,"shlwapi.lib")

namespace quota {
namespace gd=Gdiplus;
struct Gdi {
    ULONG_PTR token=0;
    Gdi(){gd::GdiplusStartupInput input; if(gd::GdiplusStartup(&token,&input,nullptr)!=gd::Ok)token=0;}
    ~Gdi(){if(token)gd::GdiplusShutdown(token);}
};
struct Surface {
    int w,h;
    HDC dc=nullptr;
    HBITMAP image=nullptr;
    HGDIOBJ prev=nullptr;
    DWORD* pixels=nullptr;
    Surface(const Surface&)=delete;
    Surface(int width,int height):w(width),h(height){
        BITMAPINFO info{};
        info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth=w;info.bmiHeader.biHeight=-h;
        info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
        dc=CreateCompatibleDC(nullptr);
        image=CreateDIBSection(dc,&info,DIB_RGB_COLORS,reinterpret_cast<void**>(&pixels),nullptr,0);
        if(!dc||!image||!pixels){
            if(dc)DeleteDC(dc);
            if(image)DeleteObject(image);
            throw std::runtime_error("bitmap");
        }
        prev=SelectObject(dc,image);
    }
    ~Surface(){
        if(prev)SelectObject(dc,prev);
        if(pixels)SecureZeroMemory(pixels,size_t(w)*h*4);
        DeleteObject(image);DeleteDC(dc);
    }
};
struct Outfit {
    wstring id,mode;
    explicit operator bool()const{return !id.empty()&&!mode.empty();}
};
inline Outfit currentOutfit(const Paths& p){
    auto [mode,label]=selectedPreset(p);
    if(label.empty())return {};
    auto theme=parse(readFile(p.theme(mode)));
    wstring id;
    if(theme.GetNamedString(L"label")==label){
        id=parse(readFile(p.state)).GetNamedString(L"last_id",L"");
        if(!validId(id))return {};
    }else{
        for(wstring name:{L"02-maid",L"03-jk",L"04-pajamas",L"05-fireworks"}){
            auto path=p.plugin/L"themes"/(name+L"-"+mode+L".json");
            if(!fs::is_regular_file(path))continue;
            auto preset=parse(readFile(path));
            if(preset.GetNamedString(L"label")!=label)continue;
            id=name.substr(3);theme=preset;break;
        }
        if(id.empty())return {};
    }
    auto papers=theme.GetNamedObject(L"wallpapers");
    wstring col(papers.GetNamedObject(L"chatColumn").GetNamedString(L"src"));
    if(col!=overlay::pathFor(id,mode) && col!=L"assets/chat-column-"+id+L"-"+mode+L".svg")return {};
    return {id,mode};
}
struct Hit {
    int x=0,y=0;
    double scale=0;
    explicit operator bool()const{return scale>0;}
};
struct Face {
    struct Sample{int x,y,r,g,b;};
    vector<Sample> samples;
    std::array<BYTE,240*212> alpha{};
    bool contains(const Hit& hit,POINT pt)const{
        if(!hit)return false;
        const int x=int((pt.x-hit.x)*2/hit.scale+120);
        const int y=int((pt.y-hit.y)*2/hit.scale+106);
        return unsigned(x)<240 && unsigned(y)<212 && alpha[y*240+x]>=80;
    }
    static std::unique_ptr<gd::Bitmap> decode(const Paths& p,const Outfit& outfit){
        auto svg=overlay::readSvg(p.plugin/(L"assets/chat-column-"+outfit.id+L"-"+outfit.mode+L".svg"));
        auto s=svg.find("class=\"chibi-peek\"");
        const string mark="data:image/png;base64,";
        s=svg.find(mark,s);
        if(s==string::npos)throw std::runtime_error("no character");
        s+=mark.size();
        auto end=svg.find('"',s);
        if(end==string::npos || end-s>400000)throw std::runtime_error("bad image");
        DWORD n=DWORD(end-s);
        vector<BYTE> bytes(n);
        if(!CryptStringToBinaryA(svg.data()+s,n,CRYPT_STRING_BASE64,bytes.data(),&n,nullptr,nullptr))throw std::runtime_error("png");
        winrt::com_ptr<IStream> stream;
        stream.attach(SHCreateMemStream(bytes.data(),n));
        if(!stream)throw std::runtime_error("stream");
        gd::Bitmap image(stream.get());
        if(image.GetWidth()!=240 || image.GetHeight()!=212)throw std::runtime_error("unsupported size");
        auto copy=std::unique_ptr<gd::Bitmap>(image.Clone(0,0,240,212,PixelFormat32bppARGB));
        if(!copy || copy->GetLastStatus()!=gd::Ok)throw std::runtime_error("bitmap clone");
        return copy;
    }
    void load(gd::Bitmap& bmp){
        samples.clear();
        gd::BitmapData bits{};gd::Rect area(0,0,240,212);
        samples.reserve(512);
        if(bmp.LockBits(&area,gd::ImageLockModeRead,PixelFormat32bppARGB,&bits)!=gd::Ok)throw std::runtime_error("png pixels");
        for(int y=0;y<212;y++){
            auto row=reinterpret_cast<BYTE*>(bits.Scan0)+y*bits.Stride;
            for(int x=0;x<240;x++){
                auto px=row+x*4;
                alpha[y*240+x]=px[3];
                // Eyes, sparkles and the lower edge can change or be occluded.
                if(y>=180 || (x>=60&&x<178&&y>=83&&y<=148) ||
                   (x>155 && y>40 && y<100) || px[3]<250 || (x%10!=6) || (y%10!=5))continue;
                samples.push_back({x-120,y-106,px[2],px[1],px[0]});
            }
        }
        bmp.UnlockBits(&bits);
        if(samples.size()<64)throw std::runtime_error("no template");
        std::mt19937 rng(37);
        std::shuffle(samples.begin(),samples.end(),rng);
    }
    Hit match(const Surface& buf,int clickX,int clickY,double dpiScale)const{
        if(samples.size()<64)return {};
        Hit best;
        double bestCost=28;
        struct Point {int dx,dy;const Sample* sample;};
        vector<Point> points;
        points.reserve(samples.size());
        auto scan=[&](double scale,int aroundX,int aroundY,int rx,int ry,int step){
            points.clear();
            for(auto& s:samples)points.push_back({int(std::lround((s.x+.5)*scale/2)),int(std::lround((s.y+.5)*scale/2)),&s});
            const int total=int(points.size()),w=buf.w,h=buf.h;
            const int top=std::max(int(44*scale),aroundY-ry),bottom=std::min(h-int(38*scale)-1,aroundY+ry);
            const int left=std::max(int(52*scale),aroundX-rx),right=std::min(w-int(53*scale)-1,aroundX+rx);
            for(int y=top;y<=bottom;y+=step)for(int x=left;x<=right;x+=step){
                int ax=int((clickX-x)*2/scale+120),ay=int((clickY-y)*2/scale+106);
                if(ax<0||ax>=240||ay<0||ay>=212||alpha[ay*240+ax]<80)continue;
                int sum=0,close=0;
                bool rejected=false;
                for(int i=0;i<total;i++){
                    const auto& q=points[i];
                    int xx=x+q.dx,yy=y+q.dy;
                    if(unsigned(xx)>=unsigned(w)||unsigned(yy)>=unsigned(h)){rejected=true;break;}
                    auto px=buf.pixels[yy*w+xx];
                    auto& c=*q.sample;
                    int dist=(abs(int((px>>16)&255)-c.r)+abs(int((px>>8)&255)-c.g)+abs(int(px&255)-c.b))/3;
                    sum+=std::min(75,dist);
                    if(dist<26)++close;
                    if((i==11 && sum>440)||(i==31 && sum>930)||sum>=bestCost*total){rejected=true;break;}
                }
                if(!rejected && close*100>=total*57 && double(sum)/total<bestCost){
                    bestCost=double(sum)/total;best={x,y,scale};
                }
            }
        };
        for(double mult:{1.,.9,1.1,.8,1.25,.75,1.5,.67,1.75,.5,2.}){
            double s=mult*dpiScale;
            if(s<.48 || s>3.1)continue;
            scan(s,clickX,clickY,int(54*s)+1,int(54*s)+1,std::max(1,int(std::round(1.8*s))));
            if(bestCost<13)break;
        }
        if(bestCost>18){
            for(double s=.55;s<=std::min(3.05,dpiScale*2.1);s+=.06)
                scan(s,clickX,clickY,int(54*s)+1,int(54*s)+1,std::max(1,int(2*s)));
        }
        if(best){
            auto init=best;
            for(int j=-5;j<=5;j++)scan(init.scale+j*.01,init.x,init.y,5,5,1);
        }
        return bestCost<22?best:Hit{};
    }
    Hit atPointer(HWND target,POINT pt,double scale)const{
        RECT bounds{};
        if(!GetWindowRect(target,&bounds)||!PtInRect(&bounds,pt)||
            GetForegroundWindow()!=target || GetAncestor(WindowFromPoint(pt),GA_ROOT)!=target)return {};
        int radius=int(std::ceil(std::min(3.1,scale*2.1)*112));
        int x=std::max(int(bounds.left),int(pt.x)-radius),y=std::max(int(bounds.top),int(pt.y)-radius);
        int w=std::min(int(bounds.right),int(pt.x)+radius)-x,h=std::min(int(bounds.bottom),int(pt.y)+radius)-y;
        if(w<50||h<48)return {};
        Surface patch(w,h);
        HDC screen=GetDC(nullptr);
        if(!screen)return {};
        BOOL ok=BitBlt(patch.dc,0,0,w,h,screen,x,y,SRCCOPY);
        ReleaseDC(nullptr,screen);
        if(!ok)return {};
        GdiFlush();
        auto hit=match(patch,pt.x-x,pt.y-y,scale);
        if(hit){hit.x+=x;hit.y+=y;}
        return hit;
    }
};
}
