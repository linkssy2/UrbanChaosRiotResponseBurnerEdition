// Original shared Xbox Live/System Link picker 2756B0 owns its nine maps.
static uint32_t multiplayer_owner=0,multiplayer_action=0;
static bool MultiplayerValid(uint32_t owner){
    if(!hf_settled()||!menu_pointer_readable(owner,0x30)||MEM32(owner)!=0x489118||
       MEM32(owner+4)!=0x51CED8||MEM32(owner+0x0C)!=0x255960||MEM32(owner+0x14)>=9)return false;
    const uint32_t modal=MEM32(owner+0x1C);
    return menu_pointer_readable(modal,0x14)&&MEM32(modal)==0x485C84&&!MEM32(modal+4);
}
static void FrontendMultiplayerCapture(){
    if(!MultiplayerValid(multiplayer_owner)||!ucrr_native_frontend_enabled())return;
    UcHybridFrontendSnapshot s{};s.owner=multiplayer_owner;s.kind=TRIAL_HF_MULTILEVELS;
    s.count=9;s.selected=MEM32(multiplayer_owner+0x14);s.back_action=MEM32(0x485A18);
    std::strcpy(s.title,"NewFrontEnd-HostGame-1");
    for(unsigned i=0;i<9;++i){
        auto& row=s.rows[i];row.row=0x501268+24*i;row.table=0x489118;row.index=i;
        row.callback=MEM32(multiplayer_owner+0x0C);row.enabled=1;row.actions=UC_HF_ROW_ACTIVATE;
        if(!menu_pointer_readable(row.row,24)||!hf_text(MEM32(0x4FF104+4*i),row.label))return;
    }
    menu_seen=1;menu_render_count=1;hf_pending=s;
}
static void FrontendMultiplayerEnter(){
    multiplayer_owner=g_ecx;multiplayer_action=0;
    if(MultiplayerValid(multiplayer_owner)){menu_seen=1;menu_render_count=1;}
    else if(hf_view.kind==TRIAL_HF_MULTILEVELS)TrialFrontendPublish({});
}
static bool FrontendMultiplayerInput(){
    const uint32_t owner=g_esi;
    if(owner!=multiplayer_owner||!MultiplayerValid(owner)||!xbox_KeyboardMode()||
       !FrontendGuestOwns(owner,TRIAL_HF_MULTILEVELS)||hf_view.kind!=TRIAL_HF_MULTILEVELS||
       hf_view.owner!=owner||hf_view.screen!=menu_screen)return false;
    UcHybridFrontendAction a{};if(!TrialFrontendTakeAction(a))return false;
    if(a.epoch!=hf_view.epoch||a.screen!=menu_screen||a.owner!=owner)return false;
    if(a.kind==UC_HF_BACK){multiplayer_action=UC_HF_BACK;return false;}
    if((a.kind!=UC_HF_SELECT&&a.kind!=UC_HF_ACTIVATE)||a.index>=9||
       a.row!=0x501268+24*a.index||hf_view.rows[a.index].row!=a.row||
       hf_view.rows[a.index].callback!=MEM32(owner+0xC))return false;
    char label[128]{};
    if(!hf_text(MEM32(0x4FF104+4*a.index),label)||std::strcmp(label,hf_view.rows[a.index].label))return false;
    if(a.kind==UC_HF_ACTIVATE)multiplayer_action=UC_HF_ACTIVATE;
    const bool changed=MEM32(owner+0x14)!=a.index;
    if(changed){MEM32(owner+0x14)=a.index;MEM32(MEM32(owner+4))=a.index;MEMF(owner+0x18)=0;}
    return changed;
}
static bool FrontendMultiplayerQuery(){
    if(!multiplayer_action||g_esi!=multiplayer_owner||!MultiplayerValid(multiplayer_owner)||
       !xbox_KeyboardMode()||!FrontendGuestOwns(multiplayer_owner,TRIAL_HF_MULTILEVELS)||
       !menu_pointer_readable(g_esp,8))return false;
    return (multiplayer_action==UC_HF_ACTIVATE&&MEM32(g_esp)==0x275AC1&&MEM32(g_esp+4)==0x16)||
        (multiplayer_action==UC_HF_BACK&&MEM32(g_esp)==0x275B11&&MEM32(g_esp+4)==MEM32(0x485A18));
}
static bool FrontendMultiplayerPresents(){
    return xbox_KeyboardMode()&&MultiplayerValid(multiplayer_owner)&&
        TrialFrontendPresents(multiplayer_owner,TRIAL_HF_MULTILEVELS);
}
static bool FrontendMultiplayerBadge(){
    if(!FrontendMultiplayerPresents()||!menu_pointer_readable(g_esp,32)||MEM32(g_esp)!=0x27591E)return false;
    const uint32_t art=MEM32(g_esp+4);
    if(art<0x501268||art>=0x501268+9*24||(art-0x501268)%24)return false;
    const unsigned index=(art-0x501268)/24;const uint32_t texture=MEM32(art+16);
    if(!texture||g_esp<0x10200)return false;
    const auto r=TrialLevelBounds(index,9);const X86Context saved=*regs;
    const uint32_t scratch=(g_esp-128)&~15u;if(!menu_pointer_readable(scratch-32,160))return false;
    auto draw=[&](uint32_t image,float x,float y,float w,float h,uint32_t color){
        MEMF(scratch)=x;MEMF(scratch+4)=y;MEMF(scratch+8)=x+w;MEMF(scratch+12)=y+h;MEM32(scratch+16)=color;g_esp=scratch;
        if(image)kernel::CallGuest(*regs,0x65760,{image,scratch,scratch+8,scratch+16,0});
        else kernel::CallGuest(*regs,0x656D0,{scratch,scratch+8,scratch+16});
    };
    if(!index){draw(0,0,73,47,306,0xff000000);draw(0,46,73,1,306,0xff858b89);}
    if(MEM32(multiplayer_owner+0x14)==index)draw(0,r.x,r.y,r.w,r.h,0xff3d4444);
    draw(texture,r.x+2,r.y+1,24,24,0xffffffff);*regs=saved;return true;
}
static bool FrontendMultiplayerArrow(){
    return FrontendMultiplayerPresents()&&menu_pointer_readable(g_esp,4)&&
        (MEM32(g_esp)==0x275995||MEM32(g_esp)==0x2759F5);
}
