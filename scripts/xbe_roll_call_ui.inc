// The original HUD uses a 640x480 canvas with 48x36 safe margins. Keep sprites
// square on widescreen while anchoring to the game viewport. Atlas coordinates
// are shared with roll_call_hud.py, and only exist on fresh prototype imports.
struct RollCallHud {
    MenuCanvas& c;
    uint64_t texture;
    float k;
    bool extended,may;

    void Sprite(float u,float v,float tw,float th,float x,float y,float w,float h,
                unsigned turn=0,ImU32 tint=IM_COL32_WHITE)const{
        const float l=(u+.5f)/1024,t=(v+.5f)/1024,r=(u+tw-.5f)/1024,b=(v+th-.5f)/1024;
        const ImVec2 uv[]={{l,t},{r,t},{r,b},{l,b}};
        c.draw->AddImageQuad((ImTextureID)texture,c.Point(x,y),c.Point(x+w,y),
            c.Point(x+w,y+h),c.Point(x,y+h),uv[turn],uv[(turn+1)%4],uv[(turn+2)%4],uv[(turn+3)%4],tint);
    }
    void Visor(float amount)const{
        // The October lens mesh is symmetric. Fit the original 4:3 projection
        // to the view height without stretching its circles on wide displays.
        const float half=320*k;
        const int alpha=int(255*amount);
        const auto tint=IM_COL32(255,255,255,alpha);
        for(int x:{-1,1})for(int y:{-1,1})
            Sprite(896,512,128,128,320,240-240*y,x*half,240*y,0,tint);
        if(half<320){
            c.Rect(0,0,320-half,480,IM_COL32(0,0,0,alpha));
            c.Rect(320+half,0,320-half,480,IM_COL32(0,0,0,alpha));
        }
    }
    void Message(const std::string& text,int icon,float remaining,float y,bool previous,bool keyboard)const{
        if(remaining<=0||text.empty())return;
        std::string prompt;
        const char* label=text.c_str();
        if(may&&icon==3){
            constexpr char circle[]="PRESS CIRCLE TO USE";
            const auto pos=text.find(circle);
            if(pos!=std::string::npos){
                prompt=text;
                prompt.replace(pos,sizeof(circle)-1,keyboard?"PRESS G TO USE":"PRESS BACK TO USE");
                label=prompt.c_str();
            }
        }
        if(!extended){
            c.Rect(24,y,592,31,IM_COL32(5,9,12,195));
            c.Center(label,28,y+6,584,16);
            return;
        }
        // InteractHudActivate (May 1087c8) and October's icon list at 592ba8.
        // The same atlas cells carry different portraits in the two imports.
        float u=0,v=640;
        if(icon==6)u=768;
        else if(icon==(may?1:2))u=512;
        else if(may&&icon==3){u=768;v=832;}
        else if(!may&&icon==7){u=768;v=512;}
        const float portrait=u?(previous?36.f:52.f):0.f;
        const float h=portrait?portrait+6:previous?28.f:33.f;
        const float left=previous?70.f:48.f,right=640-left;
        const float xs[]={left,left+8*k,right-8*k,right},ys[]={y,y+8,y+h-8,y+h};
        const float fade=std::min(1.f,remaining*4);
        const auto tint=IM_COL32(255,255,255,int(255*fade));
        for(int row=0;row<3;++row)for(int col=0;col<3;++col)
            Sprite(256.f+8*(row*3+col),896,8,8,xs[col],ys[row],xs[col+1]-xs[col],ys[row+1]-ys[row],0,tint);
        if(portrait){
            Sprite(u,v,128,128,xs[1],y+3,portrait*k,portrait,0,tint);
            if(icon!=7)Sprite(u+128,v,128,128,xs[1],y+3,portrait*k,portrait,0,
                IM_COL32(255,255,255,int((80+48*std::cos(remaining*6))*fade)));
        }
        const float x=xs[1]+(portrait+4)*k,height=previous?14.f:16.f;
        c.Center(label,x,y+(h-height)*.5f,xs[2]-x-4*k,height,tint);
    }
    void Complete(unsigned kills)const{
        if(!extended){Sprite(0,960,512,64,320-256*k,162,512*k,64);return;}
        if(may){
            // Create_State_MissionCompleted (121968) draws the badge over the gradient.
            const float scale=std::min(k,1.f),x=320-314*scale;
            Sprite(512,576,512,64,x,368,512*scale,64);
            Sprite(0,960,512,64,x,368,512*scale,64);
            Sprite(640,832,128,128,x+500*scale,328,128*scale,128);
            Sprite(512,832,128,128,x+500*scale,328,128*scale,128);
            return;
        }
        Sprite(0,960,512,64,320-256*k,92,512*k,64);
        const float x=320-210*k;
        Sprite(512,832,512,128,x,170,512*k,128);
        // October 56ee48. Leave untracked expenses and hospital days unscored.
        const char* labels[]={"Enemies Killed","Collateral Damage","Hospital Days"};
        const auto count=std::to_string(kills);
        for(int i=0;i<3;++i){
            const float y=210.f+i*25;
            c.Text(labels[i],x+14*k,y,16,IM_COL32_WHITE,290*k);
            c.Center(i?"--":count.c_str(),x+310*k,y,96*k,16);
        }
    }
    void Meters(const roll_call::Player& p,float countdown,float operation)const{
        // May 10b650, October 116d30. One short segment followed by nine
        // slanted ones. The PC player's health is normalized to 100.
        Sprite(0,768,208,16,48,36,208*k,16);
        for(int i=0;i<10&&p.health>10*i;++i){
            if(i==0)Sprite(256,768,16,16,48+18*k,36,16*k,16);
            else Sprite(288,768,24,16,48+(29+19*(i-1))*k,36,24*k,16);
        }
        if(countdown>=0){
            const int left=int(std::min(countdown,5999.99f)*100);
            const int big[]={left/60000,left/6000%10,10,left/1000%6,left/100%10,11};
            Sprite(0,800,112,25,48,52,112*k,25);
            for(int i=0;i<6;++i)Sprite(128.f+20*big[i],800,20,20,48+(4+13*i)*k,57,20*k,20);
            Sprite(384.f+10*(left/10%10),800,10,15,48+82*k,61,10*k,15);
            Sprite(384.f+10*(left%10),800,10,15,48+92*k,61,10*k,15);
        }
        if(p.primed||operation>0){
            const float fraction=p.primed?p.grenadeFuse/3:operation;
            Sprite(512,800,100,16,320-50*k,282,100*k,16);
            Sprite(512,816,92,8,320-46*k,286,92*k*fraction,8);
        }
        if(p.melee&&!p.shield)return;
        // May 10b8f8, October 117008. Ammo panel and cartridges are stored sideways.
        const float x=592-32*k;
        Sprite(320,768,64,32,x,380,32*k,64,3);
        if(p.shield){Sprite(512,768,32,32,x,396,32*k,32);return;}
        if(p.thrown)Sprite(576,768,28,32,x+2*k,386,28*k,32);
        else if(p.weapon==roll_call::Player::Taser)Sprite(544,768,32,32,x,386,32*k,32);
        else Sprite(p.weapon==roll_call::Player::Shotgun?416:384,784,32,16,x+8*k,386,16*k,32,3);
        Sprite(384.f+10*(p.ammo/10%10),768,10,14,x+6*k,424,10*k,14);
        Sprite(384.f+10*(p.ammo%10),768,10,14,x+16*k,424,10*k,14);
    }
    void Damage(const roll_call::Player& p,float cy,float sy)const{
        const float side=cy*p.hurtX-sy*p.hurtZ,forward=sy*p.hurtX+cy*p.hurtZ;
        const bool center=!side&&!forward;
        const unsigned turn=std::abs(forward)>std::abs(side)?(forward>0?3:1):(side>0?2:0);
        // HudDamage::Damage (May 45398c) dims shielded directional hits.
        Sprite(center?128:0,832,128,128,0,0,640,480,turn,IM_COL32(255,255,255,int((p.shield&&!center?64:191)*p.hurt)));
    }
    void Crosshair(bool hit,bool friendly)const{
        const float half=32.f*trial_graphics::ReticleScale()/100;
        if(friendly){
            Sprite(768,768,64,64,320-half*k,240-half,2*half*k,2*half,0,IM_COL32(26,255,26,255));
            return;
        }
        const auto choice=trial_graphics::ReticleColor(0,hit?1:0);
        const auto rgb=choice<std::size(trial_graphics::ReticlePalette)?trial_graphics::ReticlePalette[choice]:0;
        const auto tint=rgb?IM_COL32((rgb>>16)&255,(rgb>>8)&255,rgb&255,255):hit?IM_COL32(255,112,60,255):IM_COL32_WHITE;
        Sprite(704,768,64,64,320-half*k,240-half,2*half*k,2*half,0,tint);
        Sprite(640,768,64,64,320-half*k,240-half,2*half*k,2*half,0,tint);
    }
    void Bracket(ImVec2 p,ImU32 tint)const{
        const float x=(p.x-c.origin.x)/c.sx,y=(p.y-c.origin.y)/c.sy;
        const float r=std::min(9.f/c.sy,9.f);
        for(unsigned i=0;i<4;++i)
            Sprite(608,768,32,32,x-(i==0||i==3?r*k:0),y-(i<2?r:0),r*k,r,(4-i)%4,tint);
    }
};

// Both imports share input and mixer preferences. Keep them outside the
// validated map directories so that a fresh import leaves them intact.
struct RollCallOptions {
    uint32_t master=100,music=100,effects=100,speech=100;
    uint32_t mouse=100,stick=100,deadzone=26;
    bool invertMouse=false,invertStick=false,hud=true,reticle=true,toggleAim=false;
    bool legacyHints=false; // Preserve the version 1 slot when sharing preferences with older builds.
    enum Action { Forward, Reverse, Left, Right, Use, Reload, Crouch, Shield, Swap, Turn, ActionCount };
    ImGuiKey keys[ActionCount]={ImGuiKey_W,ImGuiKey_S,ImGuiKey_A,ImGuiKey_D,ImGuiKey_E,
        ImGuiKey_R,ImGuiKey_C,ImGuiKey_LeftShift,ImGuiKey_Tab,ImGuiKey_Space};
    static bool Allowed(ImGuiKey key){
        return (key>=ImGuiKey_A&&key<=ImGuiKey_Z&&key!=ImGuiKey_Q&&key!=ImGuiKey_F&&key!=ImGuiKey_N&&key!=ImGuiKey_G)||
            (key>=ImGuiKey_0&&key<=ImGuiKey_9)||key==ImGuiKey_Tab||key==ImGuiKey_Space||key==ImGuiKey_LeftShift;
    }
    const char* Name(Action i)const{return keys[i]==ImGuiKey_LeftShift?"Shift":ImGui::GetKeyName(keys[i]);}
    bool Held(Action i)const{return ImGui::IsKeyDown(keys[i])||(keys[i]==ImGuiKey_LeftShift&&ImGui::GetIO().KeyShift);}
    void Volume()const{roll_call::music::SetVolume(master,music,effects,speech);}
    static constexpr auto path=L"roll-call-options.cfg";
    static RollCallOptions Load(){
        RollCallOptions p;
        std::ifstream in{std::filesystem::path(path)};
        unsigned version;
        if(!(in>>version>>p.master>>p.music>>p.effects>>p.speech>>p.mouse>>p.stick>>p.deadzone
               >>p.invertMouse>>p.invertStick>>p.hud>>p.reticle>>p.legacyHints>>p.toggleAim)||
           version!=1||std::max({p.master,p.music,p.effects,p.speech})>100||
           p.mouse<10||p.mouse>300||p.stick<10||p.stick>300||p.deadzone>50)return {};
        for(auto& key:p.keys){
            int n;
            if(!(in>>n)||n<ImGuiKey_NamedKey_BEGIN||n>=ImGuiKey_NamedKey_END||(n!=ImGuiKey_G&&!Allowed(ImGuiKey(n)))||
               std::find(p.keys,&key,ImGuiKey(n))!=&key)return {};
            key=ImGuiKey(n);
        }
        // Older preferences allowed G. Restore just that binding to an unused
        // default key, preserving the rest of the player's controls and mixer.
        const auto end=p.keys+ActionCount;
        if(auto g=std::find(p.keys,end,ImGuiKey_G);g!=end){
            const RollCallOptions defaults;
            const auto original=defaults.keys[g-p.keys];
            if(std::find(p.keys,end,original)==end)*g=original;
            else for(auto key:defaults.keys)if(std::find(p.keys,end,key)==end){*g=key;break;}
        }
        return p;
    }
    bool Save()const{
        std::ostringstream out;
        out<<"1\n"<<master<<' '<<music<<' '<<effects<<' '<<speech<<'\n'<<mouse<<' '<<stick<<' '
           <<deadzone<<' '<<invertMouse<<' '<<invertStick<<'\n'<<hud<<' '<<reticle<<' '<<legacyHints<<' '<<toggleAim<<'\n';
        for(auto key:keys)out<<int(key)<<' ';
        const std::string bytes=out.str();
        const std::wstring temp=std::wstring(path)+L"."+std::to_wstring(GetCurrentProcessId())+L".tmp";
        HANDLE file=CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file==INVALID_HANDLE_VALUE)return false;
        DWORD written=0;
        const bool ok=WriteFile(file,bytes.data(),DWORD(bytes.size()),&written,nullptr)&&written==bytes.size()&&FlushFileBuffers(file);
        CloseHandle(file);
        if(ok&&MoveFileExW(temp.c_str(),path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return true;
        DeleteFileW(temp.c_str());return false;
    }
};

void RollCallGraphics(roll_call::Map& map){
    const auto graphics=trial_graphics::Snapshot(0);
    map.fov=graphics.fov;map.weaponFov=graphics.weapon_fov;
    map.sceneryLights=graphics.scenery;map.actorLights=graphics.characters;map.distanceFog=TrialDistanceFog;
}

// Owned by the same main-menu identity and release gate as Cheats.
void RollCallUi(const ImGuiViewport* view){
    using namespace roll_call;
    using Prefs=RollCallOptions;
    static Prefs saved=Prefs::Load(),edit;
    using Menu=RollCallMenu;
    const auto& list=Installed();
    static TrialFrontendReleaseGate gate;
    auto& menu=rc_menu;
    bool ready=gate.Accept(navigation_generation.load(),UiHeld());
    const unsigned events=frontend_events.exchange(0);
    const bool accept=TakeNativeConfirm(ready)||(ready&&(events&4));
    const bool keyboard=xbox_KeyboardMode();
    const bool startDown=(buttons.load()&16)!=0;
    const bool startPressed=!keyboard&&startDown&&!menu.startHeld;
    menu.startHeld=startDown;
    bool back=ready&&((events&8)||ImGui::IsKeyPressed(ImGuiKey_Escape,false)||
        ImGui::IsKeyPressed(ImGuiKey_Q,false)||(active&&startPressed)||
        ((!active||menu.page==RollCallMenu::Paused)&&ImGui::IsMouseClicked(1,false)));
    auto capture=[&](bool play){
        if(play){
            RollCallGraphics(*active);
            menu.aimHeld=menu.aimLatched=false;
        }
        playing=play;mouse_x=mouse_y=0;
        TrialGraphicsInputChanged();
        ++navigation_generation;ready=back=false;
    };
    auto leaveMap=[&](RollCallMenu::Page page){
        active.reset();music::Explore(false);menu.page=page;menu.level=nullptr;
        capture(false);
    };
    if(active&&render_error){
        message="Could not draw this map. Please try again.";
        leaveMap(RollCallMenu::Levels);
    }else if(active&&menu.page!=RollCallMenu::Paused&&back){
        menu.page=RollCallMenu::Paused;menu.pauseFocus=0;menu.confirmRestart=false;
        active->skipHold=0;
        capture(false);
    }
    if(active)music::Pause(menu.page==RollCallMenu::Paused||ImGui::GetIO().AppFocusLost);
    if(active&&menu.page!=RollCallMenu::Paused){
        auto& map=*active;
        const auto& io=ImGui::GetIO();
        auto& game=map.game;
        auto& player=game.player;
        auto& script=game.events;
        const float dt=std::clamp(io.DeltaTime,0.f,.08f);
        const auto dx=mouse_x.exchange(0),dy=mouse_y.exchange(0);
        const auto running=Events::Outcome::Running;
        bool advance=ready&&!io.AppFocusLost&&!TrialOnlineGuideOpen();
        if(advance)map.cine.Ending(dt,script);
        if(!TrialOnlineGuideOpen())ImGui::SetMouseCursor(ImGuiMouseCursor_None);
        if(advance&&map.cine.active){
            map.skipHold=ImGui::IsMouseDown(0)?map.skipHold+dt:0.f;
            if(!map.cine.Step(dt,script,accept||map.skipHold>=.65f)){
                music::StopOpening();
                map.waitRelease=true;
            }
            advance=false;
        }else if(advance&&map.waitRelease){
            map.waitRelease=ImGui::IsMouseDown(0)||UiHeld();
            advance=false;
        }
        if(advance){
            if(ImGui::IsKeyPressed(ImGuiKey_N,false)){
                menu.aimLatched=false;
                map.Spawn(map.start+1);music::Explore(true,true);
            }else if(ImGui::IsKeyPressed(ImGuiKey_F,false)||((!player.health||script.outcome!=running)&&(events&4))){
                menu.aimLatched=false;
                map.Spawn(script.outcome==Events::Outcome::Complete?0:map.start);
                music::Explore(true,true);
            }
            if(map.cine.active||script.outcome!=running)advance=false;
        }
        if(advance){
            const uint64_t axes=keyboard?0:sticks.load();
            const unsigned pad=keyboard?0:buttons.load();
            auto stick=[&](int shift){
                int n=int16_t(axes>>shift);
                const int dead=saved.deadzone==26?8500:int(saved.deadzone*32768/100);
                return (n<0?-1.f:1.f)*std::max(0,std::abs(n)-dead)/float(32768-dead);
            };
            auto key=[](ImGuiKey k){return ImGui::IsKeyDown(k)?1.f:0.f;};
            if(player.health>0){
                script.Step(dt,map.walker.feet,map.walker.height);
                map.cine.Step(0,script);
            }
            game.SyncDoors(map.faces,map.walker);
            map.notice=std::max(0.f,map.notice-dt);
            map.SetCheckpoint(script.checkpoint);
            const bool control=player.health>0&&script.outcome==running&&!map.cine.active;
            const bool thermalDown=(pad&32)!=0;
            if(control&&script.ThermalAvailable()&&((thermalDown&&!menu.thermalHeld)||ImGui::IsKeyPressed(ImGuiKey_G,false)))
                script.thermal=!script.thermal;
            menu.thermalHeld=thermalDown;
            if(control){
                const float look=dt*2.6f/player.zoom,mouse=keyboard?.0024f*saved.mouse/100/player.zoom:0;
                map.yaw+=(stick(32)*saved.stick/100+key(ImGuiKey_RightArrow)-key(ImGuiKey_LeftArrow))*look+dx*mouse;
                if(ImGui::IsKeyPressed(saved.keys[Prefs::Turn],false))map.yaw+=3.14159265f;
                const float pitch=stick(48)*saved.stick/100*(saved.invertStick?-1:1);
                map.pitch=std::clamp(map.pitch+(pitch+key(ImGuiKey_UpArrow)-key(ImGuiKey_DownArrow))*look+
                    dy*mouse*(saved.invertMouse?1:-1),-1.48f,1.48f);
            }
            if(script.ready&&control){
                PlayerInput input;
                input.fire=(pad&1)||ImGui::IsMouseDown(0);
                const bool aimDown=(pad&128)||ImGui::IsMouseDown(1);
                if(aimDown&&!menu.aimHeld)menu.aimLatched=!menu.aimLatched;
                menu.aimHeld=aimDown;
                input.aim=saved.toggleAim?menu.aimLatched:aimDown;
                input.reload=(pad&4)||saved.Held(Prefs::Reload);
                input.shield=(pad&2)||saved.Held(Prefs::Shield);
                input.crouch=(pad&64)||io.KeyCtrl||saved.Held(Prefs::Crouch);
                input.swap=(pad&8)||saved.Held(Prefs::Swap);
                // A local equipment preview never changes retail inventory.
                if(io.MouseWheel!=0&&!player.shield){
                    unsigned id=player.weapon;
                    for(unsigned n=0;n<13;++n){
                        id=io.MouseWheel<0?id%13+1:(id+11)%13+1;
                        if((id==1||!map.equipment[id].indices.empty())&&player.Equip(id))break;
                    }
                }
                const bool attack=player.Tick(dt,input);
                if(attack)music::Fire(player.weapon);
                const float forward=stick(16)+saved.Held(Prefs::Forward)-saved.Held(Prefs::Reverse);
                const float side=stick(0)+saved.Held(Prefs::Right)-saved.Held(Prefs::Left);
                const float cy=std::cos(map.yaw),sy=std::sin(map.yaw),cp=std::cos(map.pitch);
                game.Move(map.walker,dt,forward,side,sy,cy,map.faces);
                Vec aim{sy*cp,std::sin(map.pitch),cy*cp};
                game.Step(dt,map.walker.feet,aim,(events&4)||ImGui::IsKeyPressed(saved.keys[Prefs::Use],false),attack,map.faces);
                map.LiftStep(dt);
                game.SyncDoors(map.faces,map.walker);
            }
        }
        for(const auto& cue:script.cues)
            music::PlayCue(cue,map.walker.feet+Vec{0,game.eyeHeight,0},map.yaw);
        script.cues.clear();
        BeginMenu("Roll Call first person",view);MenuCanvas c(view,false);
        if(map.cine.active){
            c.Rect(0,451,640,29,IM_COL32(8,12,16,185));
            c.Center(keyboard?"Hold left mouse or press Enter to skip":"A   Skip",8,459,624,14,white);
            if(map.skipHold>0)c.Rect(0,477,640*std::min(1.f,map.skipHold/.65f),3,white);
            EndMenu();return;
        }
        const bool hasHud=menu.atlas.size()==1024*1024*4&&
            !std::memcmp(menu.atlas.data()+menu.atlas.size()-8,"RCHUD001",8);
        const auto texture=hasHud?TrialRollCallMenuTexture(menu.atlas.data(),menu.atlas.size(),menu.may?1:2):0;
        RollCallHud hud{c,texture,c.sx>0?c.sy/c.sx:1.f,
            texture&&!std::memcmp(menu.atlas.data()+menu.atlas.size()-16,"RCHUD002",8),menu.may};
        if(!menu.may&&hud.extended&&script.visor>0&&script.outcome==running&&player.health>0&&
           menu.atlas[(512*1024+1023)*4+3])hud.Visor(script.visor);
        if(script.outcome!=running){
            const bool complete=script.outcome==Events::Outcome::Complete;
            c.Rect(0,0,640,480,IM_COL32(7,12,20,map.cine.ending?68:185));
            if(map.cine.Fade()>0)c.Rect(0,0,640,480,IM_COL32(0,0,0,int(255*map.cine.Fade())));
            if(complete&&hud.texture)hud.Complete(game.enemiesKilled);
            else c.Center(complete?"Mission complete":"Mission failed",32,195,576,30,white);
            c.Center(complete?(keyboard?"F   Replay mission      Esc   Pause":"A   Replay mission      Start   Pause"):
                (keyboard?"F   Restart checkpoint      Esc   Pause":"A   Restart checkpoint      Start   Pause"),
                32,complete&&hud.extended&&!menu.may?315.f:245.f,576,17,white);
            EndMenu();return;
        }
        if(!script.ready){
            c.Center("Starting checkpoint...",36,400,568,18,white);
        }else if(!player.health){
            c.Rect(0,0,640,480,IM_COL32(16,0,0,155));
            c.Center("Down",100,197,440,30,white);
            c.Center(keyboard?"F   Restart checkpoint":"A   Restart checkpoint",100,246,440,17,white);
        }else{
            if(!saved.hud||!trial_player_actions::HudVisible(0)){EndMenu();return;}
            const float cy=std::cos(map.yaw),sy=std::sin(map.yaw),sp=std::sin(map.pitch),cp=std::cos(map.pitch);
            if(player.hurt>0){
                if(hud.texture)hud.Damage(player,cy,sy);
                else c.Rect(0,0,640,480,IM_COL32(160,0,0,int(player.hurt*72)));
            }
            const float focal=view->Size.y*.5f*player.zoom/std::tan(std::clamp(map.fov,40u,100u)*.00872664626f);
            auto project=[&](Vec point,ImVec2& pixel){
                Vec delta=point-map.walker.feet-Vec{0,game.eyeHeight,0};
                const float z=Dot(delta,{sy*cp,sp,cy*cp});
                if(z<4)return false;
                const float f=focal/z;
                pixel={view->Pos.x+view->Size.x*.5f+Dot(delta,{cy,0,-sy})*f,
                       view->Pos.y+view->Size.y*.5f-Dot(delta,{-sy*sp,cp,-cy*sp})*f};
                return pixel.x>view->Pos.x+10&&pixel.x<view->Pos.x+view->Size.x-10&&
                       pixel.y>view->Pos.y+10&&pixel.y<view->Pos.y+view->Size.y-10;
            };
            ImVec2 pixel;
            for(unsigned i:game.visible)if(script.Active(i)&&int(i)!=game.carried&&
                (!script.Operated(i)||script.Rescue(i))&&!game.actors[i].escort&&project(game.Target(i),pixel)){
                const auto color=game.use==int(i)?white:IM_COL32(226,181,91,220);
                if(hud.texture){hud.Bracket(pixel,color);continue;}
                const float r=std::min(8.f,6.f*c.sy);
                c.draw->AddCircleFilled(pixel,r,IM_COL32(5,15,24,190));
                c.draw->AddCircle(pixel,r,color,12,1.5f);
            }
            for(auto& t:game.throws)if(!map.equipment[t.item].projectile&&project(t.pos,pixel))
                c.draw->AddCircleFilled(pixel,4,IM_COL32(244,193,105,245));
            if(game.impactTime>0&&script.emitters.empty()&&project(game.impact,pixel))
                c.draw->AddCircle(pixel,4,game.impactHit?IM_COL32(252,87,38,255):white);
            bool breakable=false;
            if(saved.reticle&&!player.shield&&!player.reloading){
                const bool hit=game.impactHit&&game.impactTime>0;
                if(hud.texture){
                    const auto eye=map.walker.feet+Vec{0,game.eyeHeight,0};
                    const bool nearDoor=hud.extended&&game.use<0&&game.carried<0&&!player.thrown&&
                        player.weapon!=Player::Taser&&std::any_of(game.solid.begin(),game.solid.end(),
                            [&](unsigned id){return Length(script.entities[id].position-eye)<300;});
                    size_t wall=map.faces.size();float distance=0;
                    const int target=hud.extended?game.AimTarget(eye,{sy*cp,sp,cy*cp},map.faces,
                        nearDoor?&distance:nullptr,nearDoor?&wall:nullptr):-1;
                    // DamageDoor uses the two collision faces appended per solid.
                    breakable=target<0&&distance<165&&wall<map.faces.size()&&wall>=map.faces.size()-2*game.solid.size();
                    hud.Crosshair(hit,target>=0&&script.entities[target].kind=="Character"&&!script.entities[target].hostile);
                }
                else{
                    auto mid=c.Point(320,240);
                    const ImU32 col=hit?IM_COL32(255,112,60,255):white;
                    c.draw->AddCircle(mid,5*c.sy,IM_COL32(0,0,0,163),16,2.5f);
                    c.draw->AddCircle(mid,5*c.sy,col,16,1.f);
                    c.draw->AddCircleFilled(mid,1.3f*c.sy,col);
                }
            }
            char label[96];
            const float messageY=hud.texture?(script.countdown>=0?82.f:57.f):42.f;
            hud.Message(script.message,script.messageIcon,script.messageTime,messageY,false,keyboard);
            hud.Message(script.previousMessage,script.previousIcon,script.previousTime,
                messageY+(hud.extended?61.f:34.f),true,keyboard);
            if(hud.texture){
                hud.Meters(player,script.countdown,game.OperationProgress());
                if(player.reloading||player.melee)
                    c.Center(player.reloading?"Reloading":WeaponName(player.weapon),420,411,135,16,white);
            }else{
                if(script.countdown>=0){
                    const int left=int(std::ceil(script.countdown));
                    std::snprintf(label,sizeof(label),"%02d:%02d",left/60,left%60);
                    c.Center(label,220,15,200,20,white);
                }
                std::snprintf(label,sizeof(label),"Health  %d",int(player.health));
                c.Rect(18,406,127,27,IM_COL32(5,9,12,185));
                c.Text(label,28,411,16,white);
                if(player.melee)std::snprintf(label,sizeof(label),"%s",WeaponName(player.weapon));
                else std::snprintf(label,sizeof(label),"%s   %u / %u",WeaponName(player.weapon),player.ammo,player.capacity);
                c.Rect(417,406,205,27,IM_COL32(5,9,12,185));
                c.Center(player.reloading?"Reloading":label,422,411,195,16,white);
            }
            const auto use=keyboard?saved.Name(Prefs::Use):"A";
            if(game.carried>=0){
                std::snprintf(label,sizeof(label),"%s   Set down",use);
                c.Center(label,140,312,360,17,white);
            }
            else if(game.use>=0){
                auto& e=script.entities[game.use];
                const bool full=e.kind=="DM_HealthPoint"&&player.health>=100;
                const bool escort=e.kind=="Character"&&script.Rescue(game.use)==2;
                if(hud.texture){
                    const float u=e.kind.find("Door")!=std::string::npos?320.f:
                        !menu.may&&e.kind=="Character"?384.f:
                        !menu.may&&(e.kind=="TestWeapon"||e.kind=="DM_HealthPoint")?448.f:256.f;
                    if(hud.extended&&(full||escort))
                        hud.Sprite(full?832:896,768,64,64,320-32*hud.k,380,64*hud.k,64);
                    else hud.Sprite(u,832,64,64,320-32*hud.k,380,64*hud.k,64);
                }
                std::snprintf(label,sizeof(label),"%s    %s",use,
                     e.kind=="TestWeapon"?WeaponName(e.item):e.kind=="DM_HealthPoint"?"Health":
                     e.kind=="Character"?(script.Rescue(game.use)==1?"Carry":"Escort"):"Operate");
                c.Center(full?"Health full":label,140,312,360,17,white);
            }else if(breakable){
                hud.Sprite(960,768,64,64,320-32*hud.k,380,64*hud.k,64);
                c.Center(keyboard?"LMB   Break":"RT   Break",140,312,360,17,white);
            }
            const float noticeY=hud.texture&&(game.use>=0||breakable)?351.f:405.f;
            if(map.notice>0)c.Center("Checkpoint reached",147,noticeY,267,17,white);
            else if(game.notice>0)c.Center(game.status.c_str(),147,noticeY,267,17,white);
        }
        EndMenu();return;
    }
    auto leave=[&](){
        message.clear();
        if(menu.page==RollCallMenu::Editions){Close();return;}
        if(menu.page==RollCallMenu::Levels)menu.page=RollCallMenu::Title;
        else{
            unsigned edition=menu.edition;
            menu.Reset();menu.edition=edition;
        }
        ++navigation_generation;
    };
    if(back&&!active&&menu.panel==Menu::None){
        leave();
        if(!PanelOpen())return;
        ready=false;
    }
    auto navigate=[&](unsigned& pos,unsigned count){
        pos=std::min(pos,count-1);
        if(!ready)return;
        if((events&1)||ImGui::IsKeyPressed(ImGuiKey_UpArrow)||ImGui::GetIO().MouseWheel>0)pos=(pos+count-1)%count;
        if((events&2)||ImGui::IsKeyPressed(ImGuiKey_DownArrow)||ImGui::IsKeyPressed(ImGuiKey_Tab)||
           ImGui::GetIO().MouseWheel<0)pos=(pos+1)%count;
    };
    BeginMenu("Roll Call DLC",view);MenuCanvas c(view);
    ImGui::BeginDisabled(!ready);
    auto choose=[&](const char* name,unsigned i,unsigned& focus,float x,float y,float w,float h){
        ImGui::PushID(int(i));const bool clicked=c.Hit(name,x,y,w,h);
        if(ready&&keyboard&&ImGui::IsItemHovered()&&PointerMoved())focus=i;
        ImGui::PopID();
        return ready&&(clicked||(accept&&focus==i));
    };
    auto openOptions=[&](){menu.optionFocus=0;RollCallPanel(Menu::Options);};
    const char* editionLabel=menu.may?"ROLL CALL    /    MAY 2004":"ROLL CALL    /    OCTOBER 2004";
    auto listFrame=[&](const char* title,const char* subtitle){
        c.SettingsFrame(bool(active),title);
        c.Text(subtitle,60,98,16,white,440);
        if(active)c.Center(menu.level->label,510,98,70,16,muted);
    };
    auto listRow=[&](const char* name,unsigned i,unsigned& focus,const char* label){
        const float y=137+39.f*i;
        const bool open=choose(name,i,focus,50,y,540,35)&&!back;
        if(open)focus=i;
        if(focus==i)c.Selection(50,y,540,35);
        c.Text(label,62,y+8,17,focus==i?white:muted,516);
        return open;
    };
    auto listPrompts=[&](const char* backLabel){
        if(keyboard)FooterPrompts(c,{{VK_RETURN,"Select"},{VK_RBUTTON,backLabel}});
        else FooterPrompts(c,{{0x103,"Navigate"},{0x101,"Select"},{0x102,backLabel}});
    };
    if(menu.panel==Menu::Options){
        listFrame("OPTIONS",editionLabel);
        constexpr const char* labels[]={"Audio","Graphics","Controls","Gameplay","Keyboard bindings","Back"};
        constexpr Menu::Panel pages[]={Menu::Audio,Menu::Graphics,Menu::Controls,Menu::Gameplay,Menu::Bindings,Menu::None};
        auto& focus=menu.optionFocus;
        navigate(focus,std::size(labels));
        for(unsigned i=0;i<std::size(labels);++i){
            if(listRow("options",i,focus,labels[i])){
                edit=saved;
                if(pages[i]==Menu::Graphics){ReadDraft();EnumerateModes();reticle_page=confirm_back=false;}
                RollCallPanel(pages[i]);break;
            }
        }
        if(back)RollCallPanel(Menu::None);
        c.Center("Graphics are shared with the main game. Other options apply to both prototypes.",40,399,560,13,muted);
        listPrompts("Back");
    }else if(menu.panel!=Menu::None){
        const bool audio=menu.panel==Menu::Audio,controls=menu.panel==Menu::Controls,keys=menu.panel==Menu::Bindings;
        const bool binding=menu.binding>=0;
        const unsigned rows=keys?unsigned(Prefs::ActionCount):controls?5u:audio?4u:3u;
        c.SettingsFrame(bool(active),audio?"AUDIO":controls?"CONTROLS":keys?"KEYBOARD BINDINGS":"GAMEPLAY");
        auto& focus=menu.settingFocus;
        if(!binding)navigate(focus,rows+3);
        const int dir=ready&&!binding?((events&16)||ImGui::IsKeyPressed(ImGuiKey_LeftArrow)?-1:
            (events&32)||ImGui::IsKeyPressed(ImGuiKey_RightArrow)?1:0):0;
        if(focus>=rows&&dir)focus=rows+(focus-rows+(dir>0?1:2))%3;
        const unsigned selected=focus;
        auto delta=[&](unsigned i){return selected==i?(dir?dir:accept?1:0):0;};
        auto slider=[&](const char* label,uint32_t& value,unsigned i,int low=0,int high=100,int step=5){
            SettingSlider(c,label,value,low,high,step,"%",i,focus,delta(i),128,34);
        };
        auto toggle=[&](const char* label,bool& value,unsigned i,const char* on="On",const char* off="Off"){
            if(SettingRow(c,label,value?on:off,i,focus,delta(i),34,128,true))value=!value;
        };
        if(audio){
            slider("Master volume",edit.master,0);slider("Music",edit.music,1);
            slider("Sound effects",edit.effects,2);slider("Speech",edit.speech,3);
            edit.Volume();
            c.Center(menu.may?"The May opening mixes radio traffic and sirens on the speech track.":
                "Music controls the October title theme.",40,324,560,14,muted);
        }else if(controls){
            slider("Mouse sensitivity",edit.mouse,0,10,300);
            slider("Controller sensitivity",edit.stick,1,10,300);
            slider("Stick deadzone",edit.deadzone,2,0,50,1);
            toggle("Invert mouse Y",edit.invertMouse,3);toggle("Invert controller Y",edit.invertStick,4);
            c.Center("LMB  Fire     RMB  Aim     Wheel  Cycle weapons     G  Thermal     Esc  Pause",40,306,560,13,muted);
            c.Center("RT  Fire    LT  Shield    LS  Crouch    RS  Aim    X  Reload    Y  Swap    A  Use    Back  Thermal    Start  Pause",40,329,560,13,muted);
            c.Center("Change movement and action keys under Keyboard bindings.",40,352,560,13,muted);
        }else if(keys){
            constexpr const char* actions[]={"Move forward","Move backward","Strafe left","Strafe right","Use",
                                            "Reload","Crouch","Shield","Swap weapon","Quick turn"};
            static_assert(std::size(actions)==Prefs::ActionCount);
            ImGui::BeginDisabled(binding);
            for(unsigned i=0;i<rows;++i){
                const float y=99+24.f*i;
                const bool click=choose("bind key",i,focus,50,y,540,22);
                if(focus==i)c.Selection(50,y,540,22);
                c.Text(actions[i],61,y+3,15,focus==i?white:muted);
                c.Text(menu.binding==int(i)?"Press a key":edit.Name(Prefs::Action(i)),414,y+3,15,focus==i?white:muted);
                if(click&&!binding&&!back){focus=i;menu.binding=int(i);message.clear();}
            }
            ImGui::EndDisabled();
            c.Center(binding?"Press a letter, number, Tab, Shift or Space. Esc cancels.":
                     "F, G, N and Q are reserved. Reusing a key swaps the two actions.",40,352,560,13,muted);
            if(binding){
                if(back)menu.binding=-1;
                else for(int n=ImGuiKey_NamedKey_BEGIN;n<ImGuiKey_NamedKey_END;++n){
                    const auto key=ImGuiKey(n);
                    if(!Prefs::Allowed(key)||!ImGui::IsKeyPressed(key,false))continue;
                    auto& old=edit.keys[menu.binding];
                    for(auto& k:edit.keys)if(k==key){k=old;break;}
                    old=key;menu.binding=-1;break;
                }
                if(menu.binding<0)++navigation_generation;
            }
        }else{
            toggle("Show HUD",edit.hud,0);toggle("Show reticle",edit.reticle,1);
            toggle("Aim mode",edit.toggleAim,2,"Toggle","Hold");
            c.Center("Reticle size and colors are in Graphics.",40,324,560,14,muted);
        }
        auto finish=[&](unsigned action){
            if(binding||!ready)return;
            if(action==1){
                Prefs defaults;
                if(audio)edit.master=edit.music=edit.effects=edit.speech=100;
                else if(controls){edit.mouse=edit.stick=100;edit.deadzone=26;edit.invertMouse=edit.invertStick=false;}
                else if(keys)std::copy_n(defaults.keys,rows,edit.keys);
                else{edit.hud=edit.reticle=true;edit.toggleAim=false;}
                message.clear();return;
            }
            if(action==0){
                if(!edit.Save()){message="Could not save Roll Call settings. Check folder permissions or cancel.";return;}
                saved=edit;
            }
            saved.Volume();RollCallPanel(Menu::Options);
        };
        const char* labels[]={"Save and Back","Defaults","Cancel"};
        ImGui::BeginDisabled(binding);
        RowStrip(c,labels,nullptr,3,395,focus>=rows?focus-rows:3,[&](unsigned i){focus=rows+i;},finish);
        ImGui::EndDisabled();
        if(back)finish(2);
        else if(accept&&selected>=rows)finish(selected-rows);
        c.Center(message.c_str(),30,429,580,12,muted);
        if(keyboard)FooterPrompts(c,{{VK_LEFT,""},{VK_RIGHT,"Change"},{VK_RETURN,"Select"},{VK_RBUTTON,"Cancel"}});
        else FooterPrompts(c,{{0x103,"Navigate"},{0x101,"Select"},{0x102,"Cancel"}});
    }else if(menu.page==RollCallMenu::Paused){
        // Keep the same map and renderer alive. Only the UI advances here.
        const bool mission=menu.level->kind==Kind::Mission;
        const bool checkpoint=mission&&active->start!=menu.initialStart;
        const unsigned count=checkpoint?5:4;
        const char* restart=mission?"Restart Mission":"Restart Map";
        const char* rows[]={"Return to Game",checkpoint?"Restart Checkpoint":restart,
                            checkpoint?restart:"Options",checkpoint?"Options":"Exit to Main Menu","Exit to Main Menu"};
        const bool confirm=menu.confirmRestart;
        auto& focus=confirm?menu.confirmFocus:menu.pauseFocus;
        const unsigned choices=confirm?2:count;
        navigate(focus,choices);
        const char* question=checkpoint&&menu.pauseFocus==1?"Restart from last checkpoint?":
            mission?"Restart this mission?":"Restart this map?";
        listFrame("GAME PAUSED",confirm?question:editionLabel);
        int choice=back?0:-1;
        for(unsigned i=0;i<choices;++i){
            const char* label=confirm?(i?"Restart":"Cancel"):rows[i];
            if(listRow(confirm?"confirm restart":"pause",i,focus,label))choice=int(i);
        }
        if(!confirm&&focus==count-1)c.Center("Return to the prototype title screen and discard current progress.",40,399,560,13,muted);
        listPrompts(confirm?"Cancel":"Resume");
        if(choice>=0){
            if(!confirm&&unsigned(choice)==count-1){
                message.clear();leaveMap(RollCallMenu::Title);
            }else if(!confirm&&unsigned(choice)==count-2){
                openOptions();
            }else if((!confirm&&choice>0)||(confirm&&choice==0)){
                menu.confirmRestart=!confirm;menu.confirmFocus=0;
                ++navigation_generation;
            }else{
                if(confirm){
                    active->Spawn(checkpoint&&menu.pauseFocus==1?active->start:menu.initialStart);
                    music::Explore(true,true);
                }
                menu.page=RollCallMenu::Levels;menu.confirmRestart=false;
                music::Pause(false);capture(true);
            }
        }
    }else if(menu.page==RollCallMenu::Editions){
        c.SettingsFrame(false,"ROLL CALL DLC");
        c.Text("2004 PROTOTYPES",48,99,17,white);
        c.Text("Early preview. Some missions and objectives are incomplete. Checkpoints last until you exit.",48,126,14,muted,545);
        const bool has_may=!list.empty()&&list.front().may;
        const unsigned count=unsigned(has_may)+unsigned(!list.empty()&&!list.back().may);
        navigate(menu.edition,count+1);
        for(unsigned i=0;i<=count;++i){
            const bool may=has_may&&i==0;
            const float y=177+45.f*i;
            const bool click=choose("edition",i,menu.edition,48,y,543,40);
            if(menu.edition==i)c.Selection(48,y,543,40);
            const auto color=menu.edition==i?white:muted;
            c.Text(i==count?"Back":may?"May 19, 2004":"October 14, 2004",60,y+10,18,color);
            if(i<count)c.Text(may?"Demo":"Milestone P4",345,y+11,16,color);
            if(click){
                menu.edition=i;
                if(i==count)Close();
                else{
                    saved.Volume();
                    if(menu.Load(may)){message.clear();++navigation_generation;}
                    else message="Menu files missing or damaged. Reimport this prototype in Manage.";
                }
                break;
            }
        }
        c.Center(message.c_str(),20,397,600,14,muted);
        listPrompts("Back");
    }else{
        const auto texture=TrialRollCallMenuTexture(menu.atlas.data(),menu.atlas.size(),menu.may?1:2);
        auto image=[&](float u,float v,float tw,float th,float x,float y,float w,float h,ImU32 color=IM_COL32_WHITE){
            if(texture)c.draw->AddImage((ImTextureID)texture,c.Point(x,y),c.Point(x+w,y+h),
                {(u+.5f)/1024,(v+.5f)/1024},{(u+tw-.5f)/1024,(v+th-.5f)/1024},color);
        };
        c.Rect(0,0,640,480,IM_COL32_BLACK);
        const bool title=menu.page==RollCallMenu::Title;
        image(title?0.f:512.f,0,512,512,0,0,640,480);
        if(title){
            // Roll Call's title quad and animated Start button, in 640x480 coordinates.
            const bool start=c.Hit("start",110,322,420,86);
            const bool hover=keyboard&&ImGui::IsItemHovered();
            image(512,512,64,64,243,338,72,72);
            const int alpha=hover?255:static_cast<int>(125+120*std::sin(ImGui::GetTime()*4));
            image(576,512,64,64,243,338,72,72,IM_COL32(255,255,255,alpha));
            if(!texture)c.Center("ROLL CALL    /    Continue",100,352,440,22);
            if(ready&&(start||accept)){
                menu.page=RollCallMenu::Levels;
                message.clear();++navigation_generation;
            }
        }else{
            if(menu.may)image(0,512,512,256,39,48,250,103);
            // The authored quad extends past x=640. Crop the transparent tail.
            else image(512,576,192,32,400,240,240,30);
            const unsigned filters=menu.may?1:3;
            const float y=menu.may?147.f:172.f;
            c.Rect(50,y-3,540,34,IM_COL32(0,0,0,180));
            if(filters>1){
                const bool prev=c.Hit("previous group",50,y-3,54,34);
                c.Arrow(75,y+13,false,ImGui::IsItemHovered()?white:muted);
                const bool next=c.Hit("next group",536,y-3,54,34);
                c.Arrow(565,y+13,true,ImGui::IsItemHovered()?white:muted);
                const bool left=prev||(events&16)||ImGui::IsKeyPressed(ImGuiKey_LeftArrow);
                if(ready&&(left||next||(events&32)||ImGui::IsKeyPressed(ImGuiKey_RightArrow))){
                    menu.filter=(menu.filter+(left?filters-1:1))%filters;menu.focus=0;message.clear();
                }
            }
            if(menu.may)c.Text("All Levels Select Screen",64,150,19);
            else c.Center(menu.filter==0?"ALL LEVELS SELECT":menu.filter==1?"GAME LEVEL SELECT":
                          "MULTIPLAYER MAPS",108,y+5,424,18);
            const Entry* rows[std::size(Catalog)]={};
            unsigned count=0;
            for(const auto& entry:list)if(entry.may==menu.may&&
                (!menu.filter||(menu.filter==1?entry.kind==Kind::Mission:entry.kind==Kind::Arena)))rows[count++]=&entry;
            if(count)navigate(menu.focus,count);
            else c.Center("No maps installed in this group",75,298,490,16);
            const float step=count>6?20.f:31.f;
            const float top=308-step*count*.5f;
            for(unsigned i=0;i<count;++i){
                auto& row=*rows[i];
                const float at=top+step*i;
                const bool click=choose("level",i,menu.focus,115,at,267,step);
                const bool lit=menu.focus==i;
                c.Rect(115,at,267,step-1,lit?IM_COL32(131,81,24,218):IM_COL32(0,0,0,135));
                if(lit)c.Selection(115,at,267,step-1);
                float baseline=at+(step-16)*.5f;
                c.Text(row.label,131,baseline,16,lit?white:muted);
                c.Text(row.kind==Kind::Test?"Weapons test":row.kind==Kind::Arena?"Arena":"Mission map",
                       205,baseline,16,lit?white:muted);
                if(click){
                    menu.focus=i;
                    if(music::LoadOpening(row)&&Open(row)){
                        menu.level=&row;menu.initialStart=active->start;
                        music::Explore(true);message.clear();capture(true);
                    }
                    else message="Missing or outdated map data. Reimport this prototype in Manage.";
                    break;
                }
            }
            c.Center(message.c_str(),20,422,600,13,white);
        }
        c.Rect(0,451,640,29,IM_COL32(0,0,0,195));
        const bool goBack=c.Hit("back",20,451,105,29);
        c.Text(keyboard?"Back":"B   Back",32,457,16,ImGui::IsItemHovered()?white:muted);
        c.Center(title?(keyboard?"Click Start or press Enter":"A   Continue"):
                       (keyboard?"Click or Enter to play":"A   Play"),138,457,364,15,white);
        if(ready&&goBack)leave();
        if(title){
            const bool options=c.Hit("options",507,451,120,29);
            c.Center(keyboard?"O   Options":"X   Options",507,457,120,16,ImGui::IsItemHovered()?white:muted);
            if(ready&&menu.page==Menu::Title&&(options||(events&64)||ImGui::IsKeyPressed(ImGuiKey_O,false)))openOptions();
        }
    }
    ImGui::EndDisabled();
    EndMenu();
}
