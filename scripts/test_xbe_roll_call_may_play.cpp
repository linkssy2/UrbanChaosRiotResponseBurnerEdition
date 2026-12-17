// Controls-only May mission, including the optional upstairs rescue.
#include "xbe_roll_call_play_fixture.h"

static void forecourt(const char* maps){
    Play r(maps,"2-01",true);
    r.go({1680,0,-355});r.wait(90);
    r.walk({{1740,0,2780},{1750,0,3600}});r.wait(360);
    r.go({1800,0,4440});r.wait(810);
    r.go({2800,0,4820});r.wait(680);
    r.walk({{4050,0,5150},{4980,0,5520}});r.wait(430);
    r.go({5000,400,6780});r.wait(250);
    r.require(r.e.Flag(13)&&r.e.Flag(15)&&!r.e.Active(447),"Meet chief and clear entrance");
    r.walk({{5800,400,6870},{5790,800,8440},{4920,800,8030}});
    r.shoot(257);
    r.walk({{4540,800,8030},{4535,800,7480}});
    r.shoot(407);
    r.go({4010,800,7400},28);r.wait(42);r.shoot(404);
    r.require(r.e.Flag(9),"Clear debris");
    r.walk({{3980,800,8420},{3977,980,8774},{3956,1200,9140}});
    r.go({4300,1200,9280},34);
    r.walk({{3950,1200,8320},{3750,1200,7600},{4100,1200,6950},{3845,1200,6430}});
    r.interact(391);
    r.require(r.e.ThermalAvailable(),"Firefighter unlocks thermal vision");
    r.walk({{3950,1200,8320},{4310,1200,9270},{3956,1200,9140},{3990,800,8360},{5058,800,8057}});
    r.drop();r.wait(100);
    r.require(r.e.Flag(11)&&!r.e.Active(442),"Carry civilian to crew");
    r.go({4170,800,7460});r.wait(95);
    r.walk({{4080,800,7160},{3810,800,6100},{4550,400,6100},{4630,400,6500},{3820,0,6450},
            {3850,0,6830},{4250,0,7500},{4160,0,8630},{4600,0,9050},{5630,0,9670}});
    r.interact(250);
    r.require(r.e.Operated(78)&&r.e.Active(265),"Open shutter");
    r.walk({{4650,0,9865},{4950,0,10150},{4400,0,11400},{6200,0,12200},{6500,0,13700}});
    r.shoot(258);
    r.walk({{6500,0,14900},{5350,0,14930}});r.wait(245);
    r.walk({{4100,0,14930},{3330,0,14960}});r.wait(150);
    r.go({2900,0,14570});r.wait(110);
    r.go({2510,0,14585});r.interact(227);
    r.require(r.e.Flag(35)&&r.g.actors[227].escort,"Free firefighter");
    for(unsigned owner:{42u,47u,172u,229u,283u,289u,312u})
        r.require(r.cues.count(0x40000000u+owner),"May character speech");
    for(unsigned id:{0x688deaeeu,0x2a88122eu,0x28ff6bddu})
        r.require(r.cues.count(id),"Firefighter and Banger exchange");
    r.walk({{4120,0,14930},{6500,0,14900},{6500,0,12500}});r.wait(380);
    r.require(r.m.start==1&&r.e.Flag(42)&&r.e.Flag(44)&&r.e.Flag(45)&&r.e.Flag(47),"Pumps");
    r.go({4870,0,12450});r.wait(250);
    r.go({4060,0,12550});r.wait(450);
    r.go({3360,0,11940});r.wait(300);
    r.go({5100,0,12040});r.wait(500);
    r.go({7400,0,12200});r.wait(500);
    r.require(r.e.Flag(39)&&r.e.Active(227)&&!r.e.Active(450),"Firefighter on duty and waves cleared");
    r.wait(270);
    r.require(r.cues.count(0x62599dd3u),"Closing radio message");
    r.complete("May 2-01");
    r.e.cues.clear();
    for(int i=0;i<210;++i)r.m.cine.Ending(r.dt,r.e);
    r.require(r.m.cine.ending&&r.m.cine.Fade()==0,"End camera after original completion");
    r.require(r.e.cues.size()==1&&r.e.cues[0].id==0x66b9a721u,"Single DramaticSurge cue");
    std::puts("PASS end camera and single DramaticSurge cue after May mission playthrough");
}

int main(int argc,char** argv){
    if(argc!=2)return 2;
    try{forecourt(argv[1]);}
    catch(const std::exception& error){std::fprintf(stderr,"%s\n",error.what());return 1;}
}
