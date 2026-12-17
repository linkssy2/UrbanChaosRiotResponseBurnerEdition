// Optional controls-only 4-01 playthrough on a private October conversion.
#include "xbe_roll_call_play_fixture.h"

static void hotel(const std::filesystem::path& maps){
    Play r(maps,"4-01");
    // Approach the hostage taker from the side, with a clear line of fire.
    r.walk({{-18,0,3914},{-2201,0,4964},{-3897,0,5233},{-4962,0,5430},
            {-5097,0,7164},{-5246,0,8369},{-7094,0,9590},{-8098,0,9803},
            {-9079,0,8911},{-10582,0,9791},{-10707,0,10582},{-10710,0,11397}});
    r.wait(100);
    if(r.e.Active(47)){
        r.go({-10750,0,11660},28);
        r.wait(100);
    }
    r.go({-10550,0,11690},30);
    for(int i=0;i<180&&r.e.Active(47);++i)r.wait(1);
    r.require(!r.e.Active(47)&&r.g.actors[317].hp>0,"Save hostage");
    r.interact(317);
    r.require(r.g.actors[317].escort,"Free hostage");
    // Lower and upper flights, then the narrow lip between the landings.
    r.walk({{-10571,0,9104},{-11014,0,8894},{-11026,500,9890},{-10840,500,9890},
            {-10840,500,8910},{-11025,500,8940},{-11025,1000,9900}});
    r.go({-11024,985,10100},32);
    r.go({-10420,985,10100},30);
    r.walk({{-10420,760,10600},{-10450,760,11760}});
    r.require(r.e.Flag(26)&&r.e.Flag(44)&&!r.e.Active(317)&&r.g.actors[317].hp>0,"Hostage handoff");
    r.shootButton(341);
    r.wait(61);
    r.go({-10315,762,12142},28);
    r.go({-11017,1108,12142},21);
    r.require(r.e.Flag(24)&&r.feet.y>1050,"Cross deployed ladder");
    r.go({-11016,1088,11940},22);
    r.require(r.feet.y>1070&&r.feet.z<11980,"Step off ladder onto landing");
    r.go({-11032,1088,11404},25);
    r.go({-11119,1130,11403},24);
    r.go({-11370,1060,11405},32);
    r.walk({{-11633,1100,11414},{-12513,1100,11417},{-12545,1100,10615},{-12586,1100,9408},
            {-12527,1100,8214},{-12011,720,7769},{-12953,500,7328},{-13395,500,8180},
            {-14211,500,8217},{-14897,500,10060},{-15700,0,10032},{-17263,0,10050},
            {-18028,0,10818},{-19100,0,11406},{-17935,500,11466},{-16260,500,11466},
            {-16243,500,12690}});
    r.go({-16242,500,13181},25);
    r.walk({{-16251,500,13879},{-15678,500,13879},{-15562,500,13159}});
    r.go({-15570,500,13110},35);
    r.interact(353);
    r.require(r.g.actors[353].escort,"Escort injured man");
    // Reach the lift via the basement and wait for the ascent with the escort.
    r.walk({{-15678,500,13879},{-16251,500,13879},{-16243,500,12690},{-14628,500,12655},
            {-14593,500,11458},{-17267,500,11484},{-19116,0,11406},{-18028,0,10818},
            {-17251,0,9388},{-17059,0,8923},{-16642,-500,8965},{-16648,-500,9806},
            {-15435,-500,9823},{-14287,-500,9978},{-13689,-485,10004}});
    r.require(r.m.start==1&&r.feet.y<0,"Pass checkpoint and board lift");
    r.wait(660);
    r.require(r.feet.y>450&&r.e.entities[353].position.y>450,"Ride lift with escort");
    r.walk({{-14280,500,10023},{-14229,500,9177},{-14211,500,8217},{-13395,500,8180},
            {-12985,500,7761},{-12953,500,7328},{-12949,0,6579},{-13199,0,5730}});
    // The second pair of ambushers have cover from the first firing position.
    r.wait(120);
    r.go({-12985,0,6000},35);
    r.wait(120);
    r.go({-13600,0,6400});
    r.wait(180);
    r.go({-13100,0,6360});
    r.wait(180);
    r.go({-13660,0,5880});
    r.wait(180);
    r.go({-12880,0,6580});
    r.wait(180);
    // Cross the last sight line laterally so the escort stays clear.
    r.go({-14150,0,6150},25);
    r.wait(120);
    r.go({-14150,0,5560},25);
    r.wait(100);
    r.go({-13500,0,6550},25);
    r.wait(160);
    r.go({-12980,0,6430},35);
    r.wait(150);
    r.go({-13199,0,5730});
    r.wait(300);
    r.require(r.e.Flag(30)&&r.e.Flag(31)&&r.e.Flag(32)&&r.g.actors[353].hp>0,"Clear ambush and evacuate");
    r.require(r.cues.count(0x40000000u+371)&&r.cues.count(0x40000000u+364),"Manager and lift dialogue");
    r.complete("October 4-01");
}

int main(int argc,char** argv){
    if(argc!=2){std::puts("Usage: test_xbe_roll_call_hotel <roll-call folder>");return 2;}
    try{
        hotel(argv[1]);
    }catch(const std::exception& error){
        std::fprintf(stderr,"%s\n",error.what());
        return 1;
    }
}
