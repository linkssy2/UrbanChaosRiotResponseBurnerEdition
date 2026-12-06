// Footer hit boxes come from the original label/icon layout, in its 640x480 canvas.
extern bool TrialMenuFooterClick(float,float,float,float);
struct OnlineFooterTarget {uint32_t screen=0,label=0,slot=0;float left=0,right=0,height=0;};
static OnlineFooterTarget online_footer_current[4],online_footer_previous[4],online_footer_pressed,online_footer_drawing;
static uint32_t online_footer_screen=0,online_footer_bank=0;
static bool OnlineFooterScreen(uint32_t owner){
    // These wrappers delegate their draw/update to +4. Never follow unbounded trees.
    for(unsigned depth=0;depth<8&&menu_pointer_readable(owner,8);++depth){
        const auto table=MEM32(owner);
        if(!menu_pointer_readable(table,8))return false;
        switch(MEM32(table+4)){
        case 0x256E80:case 0x277360:case 0x27A170:case 0x27F1D0:case 0x281070:case 0x2659C0:return true;
        }
        owner=MEM32(owner+4);
    }
    return false;
}
static void OnlineFooterBegin(){
    if(online_footer_screen==menu_screen&&hf_settled())
        std::memcpy(online_footer_previous,online_footer_current,sizeof online_footer_previous);
    else std::memset(online_footer_previous,0,sizeof online_footer_previous);
    std::memset(online_footer_current,0,sizeof online_footer_current);
    online_footer_screen=menu_screen;online_footer_bank=0;online_footer_pressed={};online_footer_drawing={};
}
static void OnlineFooterEnter(){
    if(!hf_settled()||!OnlineFooterScreen(menu_screen)||!menu_pointer_readable(g_esp+8,4))return;
    const auto bank=MEM32(g_esp+8);if(!menu_pointer_readable(bank,0x48))return;
    online_footer_bank=bank;menu_seen=1;menu_render_count=1;
    // Claim only a rendered footer click before a child list polls the mouse.
    for(const auto& t:online_footer_previous)if(t.screen==menu_screen&&t.label&&
        TrialMenuFooterClick(t.left,423.f,t.right,425.f+t.height+2.f)){online_footer_pressed=t;break;}
}
static void OnlineFooterBoundsBegin(){
    online_footer_drawing={};
    if(!online_footer_bank||!hf_settled()||g_ebp!=online_footer_bank||!menu_pointer_readable(g_esp,0x84))return;
    const auto slot=MEM32(g_esp+0x10);if(slot>3||MEM32(online_footer_bank+0x18+slot*4)!=g_edi)return;
    const auto font=MEM32(0x509704);if(!menu_pointer_readable(font,0x30))return;
    const auto face=int8_t(MEM8(font+0x2C));if(face<0||face>3)return;
    const auto metrics=MEM32(font+0x14+face*4);if(!menu_pointer_readable(metrics,4))return;
    const float height=MEMF(metrics),right=MEMF(g_esp+0x80);
    if(!isfinite(height)||height<=0||height>80||!isfinite(right)||right<0||right>640)return;
    online_footer_drawing={menu_screen,g_edi,slot,0,right,height};
}
static void OnlineFooterBoundsEnd(){
    auto t=online_footer_drawing;online_footer_drawing={};
    if(!t.label||!menu_pointer_readable(g_esp,0x84)||t.slot!=MEM32(g_esp+0x10))return;
    t.left=MEMF(g_esp+0x80);
    if(!isfinite(t.left)||t.left<0||t.left>=t.right||t.right-t.left>400)return;
    online_footer_current[t.slot]=t;
}
static bool OnlineFooterCaller(uint32_t caller){
    // Existing original command-list/back and network page input consumers only.
    return caller==0x263452||caller==0x266848||caller==0x259ACE||caller==0x259B15||
        caller==0x256ECE||caller==0x25733E||caller==0x25795B||
        (caller>=0x2780C4&&caller<=0x279C80)||(caller>=0x27ABB6&&caller<=0x27B8A5)||
        caller==0x2805D3||caller==0x281265||caller==0x2812C8||caller==0x281397;
}
static bool OnlineFooterQuery(){
    const auto& t=online_footer_pressed;
    if(!xbox_KeyboardMode()||!t.label||t.screen!=menu_screen||!hf_settled()||!online_footer_bank||
       !menu_pointer_readable(online_footer_bank,0x48)||!menu_pointer_readable(g_esp,8)||
       MEM32(online_footer_bank+0x44)||MEM32(online_footer_bank+0x18+t.slot*4)!=t.label||!OnlineFooterCaller(MEM32(g_esp)))return false;
    constexpr uint32_t actions[]={0x19,0x16,0x17,0x18};
    return MEM32(g_esp+4)==actions[t.slot];
}
