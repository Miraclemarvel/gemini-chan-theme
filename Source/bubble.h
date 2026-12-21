#pragma once
namespace quota {
using gd::Color;
using gd::REAL;
struct Palette{
    DWORD paper,header,ink,muted,edge,accent,soft,track,second;
    int ornament;
};
inline Palette palette(const Outfit& o){
    int k=o.id==L"maid"?1:o.id==L"jk"?2:o.id==L"pajamas"?3:o.id==L"fireworks"?4:0;
    constexpr DWORD ink[]={0x6437c9,0xb61961,0x3456b8,0x97521d,0xa0441e};
    constexpr DWORD bright[]={0xc0a3ff,0xffa1cd,0x9ccaff,0xffc58d,0xffc669};
    constexpr DWORD soft[]={0xeee9ff,0xffe6f1,0xe6f0ff,0xffedd8,0xffecd0};
    constexpr DWORD dark[]={0x201b33,0x301a28,0x14243c,0x2e2227,0x1e2239};
    constexpr DWORD alt[]={0x3985bb,0x8954bc,0x8459bd,0xb3636e,0xad536c};
    constexpr DWORD altD[]={0x7cd9ee,0xc6aafc,0xd0acff,0xf6aabd,0xf8a7b5};
    if(o.mode==L"dark")return {dark[k],0x18192a,0xf8f5ff,0xc2bfd2,bright[k],bright[k],dark[k],0x403c50,altD[k],k};
    return {0xfffeff,soft[k],0x2c253f,0x635e78,ink[k],ink[k],soft[k],0xeae7f0,alt[k],k};
}
inline Color rgb(DWORD n,int alpha=255){return Color(BYTE(alpha),BYTE(n>>16),BYTE(n>>8),BYTE(n));}
constexpr int width=166,height=98;
enum class Page { Gemini,Claude };
inline const Group* groupFor(const Data& rows,Page page){
    const wchar_t* name=page==Page::Gemini?L"Gemini":L"Claude / GPT";
    for(auto& row:rows)if(row.name==name)return &row;
    return nullptr;
}
struct Painter{
    gd::Graphics& g;
    const Palette c;
    gd::FontFamily font{L"Microsoft YaHei UI"};
    void dot(float x,float y,float r,Color col){
        gd::SolidBrush b(col);g.FillEllipse(&b,x-r,y-r,2*r,2*r);
    }
    void star(float x,float y,float r,DWORD col){
        gd::GraphicsPath path;
        path.AddBezier(x,y-r,x+.13f*r,y-.18f*r,x+.18f*r,y-.13f*r,x+r,y);
        path.AddBezier(x+r,y,x+.18f*r,y+.13f*r,x+.13f*r,y+.18f*r,x,y+r);
        path.AddBezier(x,y+r,x-.13f*r,y+.18f*r,x-.18f*r,y+.13f*r,x-r,y);
        path.AddBezier(x-r,y,x-.18f*r,y-.13f*r,x-.13f*r,y-.18f*r,x,y-r);
        gd::SolidBrush b(rgb(col));g.FillPath(&b,&path);
    }
    void emblem(float x,float y){
        dot(x,y,15,rgb(c.accent,24));gd::SolidBrush brush(rgb(c.accent));
        switch(c.ornament){
        case 1:{
            for(float dir:{-1.f,1.f}){
                gd::GraphicsPath p;
                p.AddBezier(x,y,x+dir*12,y-10,x+dir*11,y-5,x+dir*8,y+5);
                p.AddLine(x+dir*8,y+5,x,y);g.FillPath(&brush,&p);
            }
            dot(x,y,3,rgb(c.paper));dot(x,y,2,rgb(c.accent));break;}
        case 2:{
            for(int k=0;k<5;k++){
                double a=k*1.256637-.314159;
                dot(x+float(cos(a)*6),y+float(sin(a)*6),3.8f,rgb(c.accent,225));
            }
            dot(x,y,2.4f,rgb(c.paper));break;}
        case 3:dot(x-1,y+1,8,rgb(c.accent));dot(x+2,y-2,7.3f,rgb(c.header));star(x+6,y-3,4,c.accent);break;
        case 4:{
            gd::Pen pen(rgb(c.accent),1.8f);
            for(int k=0;k<10;k++){
                float u=float(cos(k*.6283)),v=float(sin(k*.6283));
                g.DrawLine(&pen,x+3*u,y+3*v,x+8*u,y+8*v);dot(x+11*u,y+11*v,1,rgb(c.second));
            } break;}
        default:star(x-2,y+1,10,c.accent);star(x+6,y-6,4,c.second);break;
        }
    }
    void centered(const wstring& txt,float x,float y,float w,float size,DWORD color,bool bold=false){
        gd::StringFormat fmt;
        fmt.SetFormatFlags(gd::StringFormatFlagsNoWrap);
        fmt.SetAlignment(gd::StringAlignmentCenter);
        fmt.SetLineAlignment(gd::StringAlignmentCenter);
        gd::Font f(&font,size,bold?gd::FontStyleBold:gd::FontStyleRegular,gd::UnitPixel);
        gd::SolidBrush brush(rgb(color));
        g.DrawString(txt.c_str(),int(txt.size()),&f,gd::RectF(x,y-11,w,22),&fmt,&brush);
    }
    void paint(const Usage& usage,float tail,bool below,Page page){
        // Draw one uninterrupted ellipse except where the two curves of the tail meet it.
        constexpr float cx=width*.5f,rx=cx-8.f,ry=(height-22.f)*.5f,centerY=ry+7.f;
        const float cy=below?height-centerY:centerY;
        const float x1=tail-10.f,x2=tail+9.f;
        auto angle=[](float x){return std::acos((x-width*.5f)/(width*.5f-8.f));};
        const float a1=angle(x1),a2=angle(x2);
        const float y1=centerY+ry*std::sin(a1),y2=centerY+ry*std::sin(a2);
        gd::GraphicsPath path;
        // GDI+ AddArc takes radial angles. Using parametric angles there
        // draws an unwanted chord between the ellipse and the tail.
        // Keep the ellipse and both sides of the tail on one continuous path.
        constexpr int parts=6;
        const float step=(6.28318530718f+a2-a1)/parts;
        const float bend=4.f/3.f*std::tan(step/4.f);
        float px=x1,py=y1;
        for(int i=0;i<parts;i++){
            const float a=a1+i*step,b=a1+(i+1)*step;
            const float nx=i+1==parts?x2:cx+rx*std::cos(b);
            const float ny=i+1==parts?y2:centerY+ry*std::sin(b);
            path.AddBezier(px,py,px-bend*rx*std::sin(a),py+bend*ry*std::cos(a),
                           nx+bend*rx*std::sin(b),ny-bend*ry*std::cos(b),nx,ny);
            px=nx;py=ny;
        }
        path.AddBezier(x2,y2,x2-6.f,y2+1.f,tail-2.f,centerY+ry+2,tail+1.f,centerY+ry+8);
        path.AddBezier(tail+1.f,centerY+ry+8,tail-7.f,centerY+ry+5,x1+4.f,y1-1,x1,y1);
        path.CloseFigure();
        if(below){
            gd::Matrix flip(1.f,0.f,0.f,-1.f,0.f,float(height));
            path.Transform(&flip);
        }
        for(int k=5;k>=1;k-=2){
            gd::Pen shadow(rgb(0x1b1034,9),float(k*2));shadow.SetLineJoin(gd::LineJoinRound);
            g.DrawPath(&shadow,&path);
        }
        gd::LinearGradientBrush bg(gd::PointF(0,0),gd::PointF(width,height),rgb(c.header),rgb(c.paper));
        g.FillPath(&bg,&path);gd::Pen border(rgb(c.edge,135),1.2f);g.DrawPath(&border,&path);
        const auto row=groupFor(usage.rows,page);
        const float titleY=cy-(row?20.f:11.f);
        auto saved=g.Save();
        g.TranslateTransform(cx-(page==Page::Gemini?24.f:34.f),titleY);
        g.ScaleTransform(.61f,.61f);
        emblem(0,0);
        g.Restore(saved);
        centered(page==Page::Gemini?L"Gemini":L"Claude/GPT",cx-36,titleY,94,11.5f,c.accent,true);
        if(row){
            auto quotaRow=[&](const wchar_t* label,const Bucket& bucket,float y,DWORD color){
                centered(label,cx-45,y,44,12,c.ink);
                centered(percentage(bucket.remaining),cx+1,y,44,13.5f,color,true);
            };
            quotaRow(L"5h",row->shortTerm,cy,c.accent);
            quotaRow(L"周额度",row->week,cy+19.f,c.second);
        }else{
            const bool login=usage.error.find(L"账号")!=wstring::npos||usage.error.find(L"登录")!=wstring::npos;
            auto msg=usage.busy()?L"查询中…":
                usage.error.empty()?L"暂无额度数据":login?L"请核对账号 · 右键重试":L"查询失败 · 右键重试";
            centered(msg,cx-66,cy+10,132,11.5f,c.muted);
        }
    }
};
inline void render(Surface& surface,const Usage& u,const Outfit& outfit,double scale,float tail,bool below,Page page){
    gd::Bitmap bm(surface.w,surface.h,surface.w*4,PixelFormat32bppPARGB,reinterpret_cast<BYTE*>(surface.pixels));
    gd::Graphics g(&bm);g.Clear(Color(0,0,0,0));g.ScaleTransform(float(scale),float(scale));
    g.SetSmoothingMode(gd::SmoothingModeAntiAlias);g.SetTextRenderingHint(gd::TextRenderingHintAntiAliasGridFit);
    Painter painter{g,palette(outfit)};
    painter.paint(u,tail,below,page);
    g.Flush(gd::FlushIntentionSync);
}
}
