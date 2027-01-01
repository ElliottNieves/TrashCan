#pragma once
// CPU rasterisation only when text changes. Premultiplied BGRA is uploaded
// to a private texture, never to the guest's render targets.
struct OverlayFonts {
    // Owned by the presentation thread and destroyed before GDI+ shutdown.
    std::map<unsigned,std::unique_ptr<Gdiplus::Font>> fonts[2];
    Gdiplus::Font *get(unsigned size,bool bold){
        auto &slot=fonts[bold][size];
        if(!slot)slot=std::make_unique<Gdiplus::Font>(L"Segoe UI",float(size),
            bold?Gdiplus::FontStyleBold:Gdiplus::FontStyleRegular,Gdiplus::UnitPixel);
        return slot.get();
    }
};
struct OverlayArt {
    Gdiplus::Graphics &g;
    OverlayFonts &fonts;
    int page,picked,previous;
    using Color=Gdiplus::Color;
    static constexpr unsigned white=0xfff4f7fc,blue=0xff87cbff,dim=0xffa9b7ca,
          amber=0xffffba4b,base=0xf7101825,green=0xff73e4bc;
    void block(float x,float y,float w,float h,float r,unsigned color){
        Gdiplus::SolidBrush brush{Color(color)};
        if(!r){g.FillRectangle(&brush,x,y,w,h);return;}
        Gdiplus::GraphicsPath path;
        float d=2*r;
        path.AddArc(x,y,d,d,180,90);path.AddArc(x+w-d,y,d,d,270,90);
        path.AddArc(x+w-d,y+h-d,d,d,0,90);path.AddArc(x,y+h-d,d,d,90,90);
        path.CloseFigure();g.FillPath(&brush,&path);
    }
    void label(const wchar_t *str,float x,float y,float w,float h,unsigned size,unsigned color,
               bool bold=false,int align=0){
        auto font=fonts.get(size,bold);
        Gdiplus::StringFormat format;
        format.SetAlignment(align==1?Gdiplus::StringAlignmentCenter:align==2?Gdiplus::StringAlignmentFar:Gdiplus::StringAlignmentNear);
        format.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        format.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        Gdiplus::SolidBrush brush{Color(color)};
        g.DrawString(str,-1,font,Gdiplus::RectF(x,y,w,h),&format,&brush);
    }
    // Inside the rounded border the background consists of two translucent
    // layers. Rebuild both so text never accumulates over the old selection.
    void background(int x,int y,int w,int h){
        g.SetSmoothingMode(Gdiplus::SmoothingModeNone);
        g.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);
        block(x,y,w,h,0,0xe25f666d);
        g.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
        block(x,y,w,h,0,0xf50e1319);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    }
    void paint(int width,int height,bool menu,double fps,double source,double worst,bool statsOnly,bool volumeOnly=false){
        using namespace tp_live;
        auto &s=state();
        wchar_t rate[48],pacing[96],limit[48],info[128],signals[120];
        if(fps>0){
            swprintf_s(rate,L"%.1f FPS",fps);
            swprintf_s(pacing,L"%.2f ms   /   %.1f source FPS",1000./fps,source);
            swprintf_s(signals,L"%.1f FPS     \u00b7     %.2f ms avg     \u00b7     %.1f ms peak",fps,1000./fps,worst);
        }else{
            wcscpy_s(rate,L"\u2014 FPS");wcscpy_s(pacing,L"Measuring frames");wcscpy_s(signals,L"Measuring presentation rate");
        }
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
        if(!volumeOnly && (statsOnly || previous>=0)){
            background(20,84,664,52);
            label(signals,34,86,636,45,23,green,true);
            if(statsOnly)return;
        }else if(!volumeOnly)g.Clear(Color(0));
        auto &p=tp_controls::profile();
        wchar_t hot[24];tp_controls::keyName(p.hotkey,hot);
        if(!menu){
            block(1,1,width-2,height-2,15,0xe60b1320);
            block(18,16,5,height-32,2,amber);
            label(rate,34,1,179,height-2,30,white,true);
            if(width>320)label(pacing,211,1,325,height-2,21,dim);
            block(width-97,17,80,36,8,0xff283548);
            label(hot,width-97,17,80,36,wcslen(hot)>6?15:19,blue,true,1);
            return;
        }
        const int n=rows(page);
        const bool remap=binding(page);
        constexpr unsigned shell=0xf50e1319,rail=0xff303842,muted=0xffabb6c0;
        if(previous<0){
            block(1,1,width-2,height-2,19,0xe25f666d);
            block(3,3,width-6,height-6,17,shell);
            if(remap){
                label(L"\u2039  Controls",32,13,154,57,23,amber,true);
                label(page==Buttons?L"Controller buttons":L"Keyboard",195,13,395,57,28,white,true);
            }else{
                label(L"Settings",31,13,300,57,32,white,true);
                if(s.outputWidth)swprintf_s(info,L"%d × %d",s.outputWidth.load(),s.outputHeight.load());
                else swprintf_s(info,L"%dp",s.height.load());
                label(info,350,13,236,58,21,muted,false,2);
            }
            block(615,19,57,47,8,rail);
            label(L"\u00d7",615,14,57,52,31,white,false,1);
            block(32,78,640,2,0,rail);
            label(signals,34,86,636,45,23,green,true);
            const wchar_t *tabs[]={L"Display",L"Sound",L"Controls",L"Cheats"};
            for(int t=0;t<tabCount;t++){
                int x=28+tabWidth*t;bool active=t==group(page);
                if(active){
                    // Fit the accent to the label. The full column stays clickable.
                    constexpr int underline[]={92,76,104,84};
                    int w=underline[t],left=x+(tabWidth-w)/2;
                    block(left-15,145,w+30,56,10,0xff332d25);
                    block(left,197,w,4,2,amber);
                }
                label(tabs[t],x,143,tabWidth,56,23,active?0xfffff2d9:dim,true,1);
            }
        }
        const int entry=s.rateEntry,cap=s.maxRate;
        if(entry>=0)swprintf_s(limit,L"%d_",entry);
        else if(s.rate==0)wcscpy_s(limit,L"Unlimited");
        else swprintf_s(limit,L"%d FPS",s.rate.load());
        wchar_t zone[24],motor[24],slot[40],rateHelp[80];
        wchar_t quit[24]=L"Alt+F4",master[12],music[12],effects[12];
        if(p.quitKey)tp_controls::keyName(p.quitKey,quit);
        swprintf_s(master,L"%d%%",s.master.load());
        swprintf_s(music,L"%d%%",s.music.load());
        swprintf_s(effects,L"%d%%",s.effects.load());
        swprintf_s(zone,L"%d%%",p.dead.load());swprintf_s(motor,L"%d%%",p.strength.load());
        const int editStyle=s.player?p.style2.load():p.style.load();
        const bool editSwap=s.player?p.swap2.load():p.swap.load();
        const int deviceSlot=p.physical(s.player);
        swprintf_s(slot,L"Pad %d%s",1+deviceSlot,s.connected?L"":L"  (offline)");
        if(cap<=30)wcscpy_s(rateHelp,L"Choose a higher rate at launch to unlock this setting.");
        else swprintf_s(rateHelp,L"Type 30 to %d FPS and press Enter.%ls",cap,p.hotkey=='U'||p.quitKey=='U'?L"":L" U removes the cap.");
        auto on=[](bool value){return value?L"On":L"Off";};
        const wchar_t *names[]={L"FPS counter",L"Scene frame rate",L"Variable refresh",L"Fullscreen",
            L"Anti-aliasing",L"Soft shadows",L"Depth of field",L"Master volume",L"Music",L"Sound effects",
            L"Settings hotkey",L"Quit game hotkey",L"Edit controls for",L"Controller",L"Button icons",L"Swap face buttons",
            L"Stick dead zone",L"Vibration",L"Vibration strength",L"Controller buttons",
            L"Player 1 keyboard bindings",L"Unlimited drops",L"Boss assist",L"Weak objects",L"Persistent fire",L"Dry decomposition",L"Invincible Mottainai",L"Unlimited Mottainai reach",L"Reset to defaults",L"Quit game",L"Report a bug or performance issue"};
        const wchar_t *values[]={
            s.counter==0?L"Off":s.counter==1?L"Compact":L"Detailed",limit,
            s.rate==0?L"Uncapped":s.vrrSupport?on(s.vrr):L"Unavailable",on(s.fullscreen),
            s.aa==0?L"Off":s.aa==1?L"FXAA":s.aa==3?L"SMAA":s.aa==2?L"MSAA 2\u00d7":L"MSAA 4\u00d7",
            s.height>=1080?on(s.shadows):L"Unavailable",s.smoothFocus?(s.lens==2?L"No Blur":L"Original"):L"Unavailable",
            master,music,effects,
            s.capture && action(page,picked)==Shortcut?L"Press a key":hot,
            s.capture && action(page,picked)==QuitShortcut?L"Press a key":quit,
            s.player?L"Player 2":L"Player 1",
            slot,tp_controls::styles[editStyle],on(editSwap),zone,on(s.motors),motor,
            L"Rebind  \u203a",L"Rebind  \u203a",on(s.drops),on(s.boss),on(s.smash),on(s.burn),on(s.rot),on(s.protect),on(s.reach),L"",L"",L""};
        const wchar_t *help[]={
            L"Detailed shows average frame time and source FPS.",rateHelp,
            L"Enable VRR on the display and in the driver first.",L"F11 switches between fullscreen and windowed.",
            s.msaaFailed?L"MSAA unavailable this session. Try SMAA or FXAA.":
              s.aa==3?L"SMAA 1× smooths edges in the final image.":L"Choose the MSAA sample count in the launcher.",
            L"Smooths shadow edges above the native resolution.",L"Keep the original depth of field or turn blur off.",
            L"Adjust all sound. Set to 0% to mute the game.",
            L"Adjust music in menus and during play.",
            L"Adjust sound effects independently of music.",
            L"Select to rebind. Tap Select / View to open Settings.",
            L"Choose a shortcut or press Alt+F4 to restore the default.",
            L"Each player has their own controller, icons and buttons.",
            L"Choose a connected controller. Occupied slots swap.",
            L"Changes the prompts without moving any buttons.",
            editSwap?L"Right confirms. Bottom cancels. Left and top swap too.":L"Bottom confirms. Right cancels. Swaps both pairs.",
            L"Ignore small stick movements near the centre.",
            L"Feedback stops while Settings is open.",L"Scales both motors when vibration is on.",
            L"Reassign gameplay buttons. Menu controls stay fixed.",
            L"Change the keyboard keys for player one.",L"Stops the drop counter from going beyond two.",
            L"One hit clears it. Missed bosses break just in time.",
            L"Breakable objects shatter wherever they land.",L"Burning objects stay lit until they explode.",
            L"Decomposition balls work as if they are always underwater.",L"Protect Mottainai objects from destruction.",
            L"Helpers can grab Mottainai at any height in the bin.",L"Restore defaults for this section only.",
            s.confirmQuit?L"Unsaved progress will be lost. Select again to quit.":L"Return to the desktop.",
            L"Review diagnostics and add an optional note before sending."};
        static_assert(std::size(names)==Bind && std::size(values)==Bind && std::size(help)==Bind);
        for(int i=0;i<n;i++){
            if(previous>=0 && i!=previous && i!=picked)continue;
            int r=action(page,i),x=remap&&i>=8?356:24,y=rowTop(remap?i%8:i),w=remap?324:656;
            if(previous>=0)background(x-2,y-1,w+4,62);
            bool chosen=i==picked,available=usable(r);
            if(chosen)block(x,y,w,58,8,amber);
            else if(i%8<7)block(x+10,y+59,w-20,1,0,rail);
            unsigned text=chosen?0xff14181d:available?white:muted;
            if(remap){
                const auto& a=tp_controls::layout[i];
                wchar_t key[24];tp_controls::keyName(p.keyboard[a.guest],key);
                auto v=page==Buttons?tp_controls::name(editStyle,tp_controls::glyph(editStyle,editSwap,tp_controls::at(s.player?p.bindings2:p.bindings,i))):key;
                if(chosen && s.capture)v=L"Press\u2026";
                label(a.label,x+13,y,153,56,22,text,chosen);
                label(v,x+164,y,146,56,21,chosen?text:blue,true,2);
            }else{
                label(names[r],43,y,345,56,24,text,chosen);
                label(values[r],452,y,186,56,23,chosen?text:available?white:muted,true,1);
                if(chosen && available && (r!=Shortcut && r!=QuitShortcut && r!=PadMap && r!=KeyMap)){
                    label(L"\u2039",409,y-3,40,56,33,text,true,1);
                    label(L"\u203a",630,y-3,40,56,33,text,true,1);
                }
            }
        }
        if(volumeOnly)return;
        const int y=220+visible(page)*62;
        if(previous>=0)background(20,y-(remap?1:63),664,remap?120:182);
        if(!remap){
            const bool chosen=picked==n;
            block(24,y-62,656,58,8,chosen?amber:0xff202730);
            label(names[ReportIssue],24,y-62,656,56,22,chosen?0xff14181d:blue,true,1);
        }
        const int reset=resetRow(page);
        int resetWidth=remap?656:324;
        block(24,y,resetWidth,58,8,picked==reset?amber:0xff202730);
        label(names[Reset],24,y,resetWidth,56,22,picked==reset?0xff14181d:muted,true,1);
        if(!remap){
            bool chosen=picked==reset+1;
            block(356,y,324,58,8,chosen?amber:0xff202730);
            swprintf_s(info,L"Quit game    %ls",quit);
            label(s.confirmQuit?L"Confirm quit":info,356,y,324,56,22,chosen?0xff14181d:muted,true,1);
        }
        auto hint=picked==reset?help[Reset]:remap?L"Choose an action. Existing assignments swap places.":help[action(page,picked)];
        wchar_t deviceName[96]{};
        if(page==Controls && action(page,picked)==Device && s.connected){
            tp_controls::names().get(unsigned(deviceSlot),deviceName);
            if(wcslen(deviceName)>52)wcscpy_s(deviceName+49,47,L"...");
            hint=deviceName[0]?deviceName:L"XInput controller connected";
        }
        if(page==Buttons && !s.connected && picked!=n)hint=L"Connect the selected pad or choose another in Controls.";
        if(s.capture)hint=s.invalid?L"Key unavailable. Try another key or press Esc.":
            page==Buttons?L"Press a controller button or trigger. Esc cancels.":L"Press a new key. Esc cancels.";
        label(hint,33,y+68,638,43,21,s.capture?amber:white);
        if(previous>=0)return;
        block(32,y+125,640,2,0,rail);
        const int style=s.owner?p.style2.load():p.style.load();
        const bool swap=s.owner?p.swap2.load():p.swap.load();
        const bool ps=style==tp_controls::PlayStation,sw=style==tp_controls::Nintendo;
        label(ps?L"Tab / L1 R1    Switch tabs          \u2191 \u2193    Select          \u2190 \u2192    Change":
              sw?L"Tab / L R    Switch tabs          \u2191 \u2193    Select          \u2190 \u2192    Change":
              L"Tab / LB RB    Switch tabs          \u2191 \u2193    Select          \u2190 \u2192    Change",33,y+135,640,40,20,muted,true);
        const auto confirm=tp_controls::name(style,tp_controls::glyph(style,swap,0));
        const auto cancel=tp_controls::name(style,tp_controls::glyph(style,swap,1));
        swprintf_s(info,L"Enter / %ls    %ls",confirm,remap?L"Rebind":L"Select");
        label(info,33,y+176,318,40,20,muted,true);
        swprintf_s(info,L"Esc / %ls    %ls",cancel,s.confirmQuit?L"Cancel":remap?L"Back":L"Close");
        label(info,365,y+176,307,40,20,muted,true);
        const bool failed=s.saveError;
        block(36,y+254,10,10,5,failed?amber:green);
        label(failed?L"Could not save. Reopen Settings to retry.":
                     L"Game running    \u00b7    Changes save automatically",56,y+239,617,37,20,failed?amber:muted);
    }
};
