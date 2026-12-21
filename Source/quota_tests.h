#pragma once
#include <cstdlib>
namespace quota {
static void require(bool condition,const char* name){
    if(!condition){fprintf(stderr,"FAILED %s\n",name);exit(2);}
}
static void testQuota(const Paths& p,bool live){
    Gdi gdi;require(gdi.token!=0,"gdi");
    Hand hand;
    require(!hand.settled({25,30},100)&&!hand.settled({26,30},140)&&hand.settled({25,31},160),"short hover");
    require(!hand.settled({25,30},3600)&&!hand.settled({70,90},3620)&&hand.settled({71,90},3700),"no stationary rescan");
    auto rows=decode(parse(R"({"response":{"groups":[{"displayName":"Gemini Models","buckets":[{"window":"5h","remainingFraction":0},{"window":"weekly","remainingFraction":1}]},{"displayName":"Claude and GPT models","buckets":[{"window":"weekly","remainingFraction":-1}]},{"displayName":"unknown","buckets":[{"window":"weekly","remainingFraction":0.5}]}]}})"));
    require(rows.size()==1&&rows.front().shortTerm.remaining==0&&rows.front().week.remaining==1,"bounds");
    require(!localReset(L"2026-12-31T23:30:00.123Z").empty()&&localReset(L"").empty(),"time");
    for(auto area:{RECT{-1920,0,0,1080},RECT{0,0,1920,1080},RECT{300,80,1450,741}}){
        for(double dpi:{1.,1.25,1.5,2.})for(double zoom:{.8,1.25}){
            for(int x:{int(area.left+32),int(area.right-45)})for(int y:{int(area.top+33),int(area.bottom-119)}){
                auto pos=place(area,{x,y,dpi*zoom},dpi);
                require(pos.pos.x>=area.left&&pos.pos.y>=area.top&&pos.pos.x+pos.size.cx<=area.right&&
                    pos.pos.y+pos.size.cy<=area.bottom&&pos.tail>=46&&pos.tail<=width-46,"placement");
            }
        }
    }
    for(wstring mode:{L"light",L"dark"}){
        const auto str=mode==L"dark"?"DARK":"LIGHT";
        std::ofstream(p.home/L".gemini/config/config.json")<<"{\"userSettings\":{\"themeMode\":\"THEME_MODE_"<<str<<"\"}}";
        for(wstring name:{L"02-maid",L"03-jk",L"04-pajamas",L"05-fireworks"}){
            auto preset=parse(readFile(p.plugin/L"themes"/(name+L"-"+mode+L".json")));
            JsonObject prefs;
            prefs.SetNamedValue(L"theme-preset-"+mode,preset.Lookup(L"label"));
            std::ofstream(p.roaming/L"Antigravity/app_storage.json",std::ios::binary)<<encode(prefs);
            auto found=currentOutfit(p);
            require(found.id==name.substr(3)&&found.mode==mode,"fixed theme");
        }
    }
    Usage stale;
    require(!stale.busy()&&!stale.attempt&&!stale.pending.valid(),"no request on creation");
    stale.rows={{L"Gemini",{.8,L""},{.5,L""}}};
    stale.account=L"a@b.co";
    stale.begin(p);
    require(stale.rows.empty()&&!stale.error.empty()&&!stale.busy(),"reject missing profile");
    // A sign-in change while a request is in flight invalidates both new and cached values.
    const auto profile=p.roaming/L"Antigravity/app_storage.json";
    auto originalProfile=readFile(profile);
    std::ofstream(profile)<<R"({"agy.onboarding.lastLoginUsername":"other@example.invalid"})";
    Usage switched;
    switched.account=L"test@example.invalid";switched.rows=rows;switched.phase=Usage::Loading;
    std::promise<Result> reply;
    switched.pending=reply.get_future();reply.set_value(Result{rows,false,1});
    require(switched.tick(p)&&switched.rows.empty()&&!switched.error.empty()&&!switched.busy(),"account switch mid-refresh");
    std::ofstream(profile,std::ios::binary)<<originalProfile;
    Usage u;
    u.rows={{L"Gemini",{.836,L"今天 23:18"},{.54,L"12月27日 09:30"}},
            {L"Claude / GPT",{1,{}},{.025,L"12月28日 12:15"}}};
    require(percentage(.836)==L"84%"&&percentage(0)==L"0%"&&percentage(.004)==L"<1%"&&percentage(1)==L"100%","compact percentage");
    require(!groupFor(rows,Page::Claude)&&groupFor(rows,Page::Gemini),"no cross-group fallback");
    std::reverse(u.rows.begin(),u.rows.end());
    require(groupFor(u.rows,Page::Gemini)==&u.rows[1]&&groupFor(u.rows,Page::Claude)==&u.rows[0],"group order");
    auto h=height;
    gd::Bitmap sheet(width*5,h*4);
    gd::Graphics out(&sheet);out.Clear(rgb(0xeceaf4));
    int j=0,checks=0;
    for(wstring mode:{L"light",L"dark"})for(wstring id:{L"original",L"maid",L"jk",L"pajamas",L"fireworks"}){
        Outfit o{id,mode};
        auto bmp=Face::decode(p,o);
        Face f;f.load(*bmp);
        for(double scale:{1.,1.25,1.5,2.}){
            int cx=260,cy=242;
            Surface patch(520,484);
            {
                gd::Bitmap image(patch.w,patch.h,patch.w*4,PixelFormat32bppPARGB,reinterpret_cast<BYTE*>(patch.pixels));
                gd::Graphics g(&image);g.Clear(rgb(mode==L"dark"?0x29272a:0xf6f7ff));
                require(!f.match(patch,cx,cy,scale),"blank");
                g.SetInterpolationMode(gd::InterpolationModeHighQualityBicubic);
                g.TranslateTransform(float(cx),float(cy));g.RotateTransform(-.85f);
                g.DrawImage(bmp.get(),REAL(-60*scale),REAL(-53*scale),REAL(120*scale),REAL(106*scale));
                g.Flush(gd::FlushIntentionSync);
            }
            for(int x:{0,19,-21}){
                auto hit=f.match(patch,cx+int(x*scale),cy+int(6*scale),scale);
                if(!hit)fprintf(stderr,"style=%d scale=%.2f x=%d\n",j,scale,x);
                require(hit&&abs(hit.x-cx)<=6&&abs(hit.y-cy)<=6,"character hit");
                require(f.contains(hit,{cx+int(x*scale),cy+int(6*scale)})&&!f.contains(hit,{cx+int(80*scale),cy}),"repeat hit");
                ++checks;
            }
            require(!f.match(patch,cx-int(85*scale),cy,scale),"outside");
            Surface mask(int(120*scale),int(106*scale));
            RECT clip{0,0,mask.w,mask.h-3};
            Hand::mask(mask,f,{mask.w/2,mask.h/2,scale},{0,0},clip);
            require(!mask.pixels[0]&&mask.pixels[mask.w*(mask.h/2)+mask.w/2]>>24==1,"nonrectangular hand mask");
            require(!mask.pixels[mask.w*(mask.h-1)+mask.w/2],"hand clipped to window");
        }
        for(auto page:{Page::Gemini,Page::Claude}){
            // At the user's 125% scaling the join used to have a chord across it.
            for(double scale:{1.,1.25,1.5,2.}){
                Surface scaled(int(ceil(width*scale)),int(ceil(height*scale)));
                render(scaled,u,o,scale,120,false,page);
                for(int y=77;y<=81;y++)for(int x=115;x<=118;x++){
                    auto color=scaled.pixels[int(y*scale)*scaled.w+int(x*scale)];
                    auto paper=scaled.pixels[int(73*scale)*scaled.w+int(x*scale)];
                    for(int shift:{0,8,16,24})
                        require(abs(int((color>>shift)&255)-int((paper>>shift)&255))<=6,"tail interior seam");
                }
            }
            Surface s(width,h);
            render(s,u,o,1,std::clamp(width*.73f,46.f,width-46.f),false,page);
            require((s.pixels[width*38+58]>>24)==255&&s.pixels[0]==0,"render");
            gd::Bitmap img(s.w,s.h,s.w*4,PixelFormat32bppPARGB,reinterpret_cast<BYTE*>(s.pixels));
            out.DrawImage(&img,(j%5)*width,(j/5*2+int(page==Page::Claude))*h,width,h);
            Surface flipped(width,h);
            render(flipped,u,o,1,54,true,page);
            require((flipped.pixels[width*10+54]>>24)>120&&
                (flipped.pixels[width*40+width/2]>>24)==255&&!flipped.pixels[width-1],"inverted oval tail");
        }
        ++j;
    }
    out.Flush(gd::FlushIntentionSync);
    CLSID png={0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};
    require(sheet.Save(L"quota-preview.png",&png,nullptr)==gd::Ok,"preview");
    printf("PASS: %d avatar hits, 80 negative cases, 10 styles, 96 placements, 8 fixed presets, account checks, quota parsing, on-demand only, 80 tail checks\n",checks);fflush(stdout);
    if(!live)return;
    Paths real{env(L"LOCALAPPDATA"),env(L"APPDATA"),env(L"USERPROFILE")};
    auto look=currentOutfit(real);
    require(bool(look),"live outfit");
    Target target{real.local/L"Programs/Antigravity/Antigravity.exe"};
    require(target.find(),"live desktop process");
    Usage actual(target.pid);
    auto read=[&](bool force){
        auto start=GetTickCount64();
        actual.begin(real,force);
        require(actual.busy()&&actual.pending.valid()&&actual.forced==force,"desktop request mode");
        auto attempt=actual.attempt;
        actual.begin(real);
        require(actual.attempt==attempt&&actual.busy()&&actual.forced==force,"reuse in-flight query");
        while(actual.busy()){Sleep(10);actual.tick(real);}
        require(!actual.rows.empty()&&actual.error.empty(),"verified desktop data");
        for(auto page:{Page::Gemini,Page::Claude}){
            auto group=groupFor(actual.rows,page);
            require(group&&group->shortTerm.remaining>=0&&group->week.remaining>=0,"both periods on each page");
        }
        printf("PASS: desktop %s, 4 values, request=%llu ms checked=%llu ms\n",force?"manual refresh":"on-demand read",actual.queryMs,GetTickCount64()-start);
    };
    read(false);
    read(true);
    auto fresh=actual.rows;
    actual.discard();
    require(actual.rows.empty()&&actual.account.empty(),"no stored quota after close");
    read(false);
    for(auto page:{Page::Gemini,Page::Claude}){
        auto a=groupFor(actual.rows,page),b=groupFor(fresh,page);
        require(a&&b&&a->week.remaining==b->week.remaining&&a->shortTerm.remaining==b->shortTerm.remaining,
            "fresh versus cached readings");
    }
    auto wrong=fetchDesktop(real,target.pid,L"test-identity@example.invalid",false);
    require(wrong.mismatch&&wrong.rows.empty(),"refuse other identity before querying quota");
    auto absent=fetchDesktop(real,GetCurrentProcessId(),actual.account,false);
    require(absent.rows.empty(),"reject non-AGY parent");
    printf("PASS: mismatched account and other app rejected\n");
}
}
