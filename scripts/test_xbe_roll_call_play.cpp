// Optional controls-only playthroughs. Pass the root of a private Roll Call
// conversion. No disc material, runtime saves or generated maps are bundled.
#include "xbe_roll_call_play_fixture.h"

static void warehouse(const std::filesystem::path& maps){
    Play r(maps,"1-01");
    r.walk({{-4750,-1900,-413},{-3500,-1900,-400}});
    r.shoot(316);
    r.walk({{-2000,-1500,-100},{-1400,-1500,400},{-200,-1500,300},{0,-1500,-2300},
            {-400,-1500,-4000},{-200,-1500,-6100},{-5250,-1500,-6050},{-4550,-1500,-5400},
            {-3300,-900,-5100},{-3000,-900,-5110},{-3000,-900,-3700},{-4400,-900,-3700},{-4400,-900,-5300},
            {-5500,-900,-5300},{-5570,-900,-4752},{-5100,-900,-3560}});
    r.wait(60);
    r.go({-5000,-900,-3575});
    r.interact(85);
    r.require(r.e.Flag(8)&&r.g.actors[85].escort,"Free medic");
    r.require(r.cues.count(0x40000000u+103),"Medic rescue dialogue");
    r.walk({{-5480,-900,-4300},{-5500,-900,-5300},{-4400,-900,-5300},{-4400,-900,-3700},
            {-3000,-900,-3700},{-3000,-900,-5110},{-3296,-900,-5131},{-4200,-1500,-5400},
            {-5350,-1500,-6050},{-200,-1500,-6150},{705,-1500,-4170},
            {1650,-1500,-6550},{2420,-1100,-6470},{2500,-1100,-5800},{1700,-1100,-5800},
            {1700,-1100,-4200},{2500,-1100,-4200},{2500,-1100,-3000},{1999,-1100,-3016},
            {1600,-1100,-1900},{1630,-1100,-220}});
    r.interact(506);
    r.require(r.g.carried==506,"Pick up civilian");
    // Stay on the solid west side of the damaged footbridge while carrying.
    r.go({1510,-1100,-970},25);
    r.go({1510,-1100,-1550},25);
    r.walk({{1600,-1100,-1900},{1600,-1100,-3000},{2500,-1100,-3000},{2500,-1100,-4200},
            {1700,-1100,-4200},{1700,-1100,-5800},{2500,-1100,-5800},{2420,-1100,-6550},
            {1650,-1500,-6560},{1650,-1500,-6050}});
    r.wait(2);
    r.require(r.e.Enabled(178),"Reach medic handoff");
    r.drop();
    r.go({168,-1500,-5987});
    r.wait(95);
    r.require(r.e.Flag(37)&&r.e.Flag(9)&&r.e.Flag(34),"Medic treats casualty and opens door");
    for(unsigned id:{98u,95u,92u})r.require(r.cues.count(0x40000000u+id),"Medic follow-up dialogue");
    r.complete("October 1-01");
}

static void smokeRooms(const std::filesystem::path& maps){
    Play r(maps,"2-01");
    r.go({410,-100,0});
    // Scan the far rooftops as well as the alley for barrel throwers.
    r.range=6500;
    r.interact(27);
    r.require(r.cues.count(0x40000000u+67),"Fire crew dialogue");
    r.walk({{-80,-48,900},{-180,-50,2140}});
    r.shoot(180);
    r.wait(10);
    r.go({-480,0,2133});
    r.interact(183);
    r.go({-671,-101,95});
    r.wait(3);
    r.require(r.g.carried==183&&r.e.Flag(35)&&r.e.Flag(81),"Paramedic handoff");
    r.drop();
    r.go({-120,0,3400});
    r.shoot(96);
    r.walk({{-100,0,4470},{-1060,0,4470}});
    r.shoot(176);
    r.go({-2050,0,4510});
    r.shootButton(108);
    r.walk({{-2820,0,4130},{-1970,500,4150}});
    r.require(r.e.Flag(15)&&r.feet.y>480,"Climb deployed fire escape");
    r.shoot(106);
    r.go({-1800,500,3600});
    r.shoot(107);
    r.walk({{-2960,500,3350},{-2906,500,2187},{-2228,500,2108},{-2286,750,2937},
            {-1740,750,2953},{-1780,1000,2170},{-1094,1000,2942},{-1488,1000,3304},
            {-2304,1200,3291},{-2262,1400,2706}});
    r.shoot(654);
    // Clear the thrower near the stair exit before crossing the roof.
    r.walk({{-1757,1600,2652},{-1690,1580,2350},{-1250,1580,2350},
            {-1027,1580,2743},{-757,1580,3081},{-765,1580,2700}});
    r.wait(120);
    // Expose both firing angles to clear the rooftop waves. The medic
    // crosses the other roof to deploy the ladder before we can cross.
    r.walk({{-760,1580,1800},{-960,1580,1250},{-3170,1725,1250},
            {-1860,1580,3700},{-560,1580,3800}});
    for(int i=0;i<900&&!r.e.Flag(50);++i)r.wait(1);
    r.require(r.e.Active(520)&&r.e.Flag(50),"Medic lowers ladder");
    r.walk({{-750,1580,3050},{-550,1620,3050},{230,1834,3050},{375,1800,2745},
            {1200,1800,2180},{3400,1700,2360},{3700,1700,3800}});
    r.require(r.e.Flag(54)&&r.e.Active(548)&&r.e.Active(578),"Smoke rooms active");
    r.require(r.e.ThermalAvailable(),"Medic unlocks thermal vision");
    r.shoot(664);
    r.go({3030,1700,3820});
    r.interact(548);
    r.walk({{3830,1700,3850},{3850,1700,6050},{4380,1550,6210}});
    r.wait(3);
    r.require(r.g.carried==548,"First smoke room");
    r.drop();
    r.walk({{4702,1503,6736},{4677,1503,7145},{4365,1695,7153},
            {3830,1700,7030},{3510,1700,7300}});
    r.require(r.feet.y>1680,"Return up smoke room stairs");
    r.shoot(651);
    r.go({3080,1700,7120});
    r.interact(578);
    r.walk({{3440,1700,7300},{3830,1700,7030},{4365,1695,7153},
            {4677,1503,7145},{4702,1503,6736},{4380,1503,6170}});
    r.wait(4);
    r.require(r.g.carried==578,"Second smoke room");
    r.drop();
    r.wait(30);
    // Trigger 603 requires both civilians inside the same bounds. The disc
    // records their rescue, but this revision has no victory command.
    r.require(r.e.Flag(75)&&r.e.Flag(76)&&r.e.Flag(79)&&!r.e.Active(653),"Civilians safe");
    r.require(r.g.ai.trucks.size()==11&&!r.e.Flag(48),"Truck approaches loaded");
    r.walk({{4590,1503,5980},{4940,1270,5898},{5501,1025,5915},{5514,780,6395},
            {5511,500,6831},{5900,500,8100},{6086,500,9459}});
    r.wait(2400);
    r.require(r.e.Flag(48)&&r.e.Active(356)&&r.e.Active(335)&&r.e.Active(324)&&r.e.Active(307),
              "All four truck waves");
    for(const auto& t:r.g.ai.trucks){
        auto pos=r.e.entities[t.driver].position;
        r.require(r.mounted.count(t.id),"Mounted shooter visible during approach");
        r.require(!r.e.Active(t.driver)&&pos.y>590&&pos.y<610,"Mounted shooter engaged and retired");
    }
    r.require(r.e.Flag(38)&&!r.e.Active(358)&&!r.e.Active(314),"Last wave cleanup");
    // The original fourth controller tries to re-create itself while live.
    // No exit is scripted beyond the crane. Stop before the road mesh ends.
    r.walk({{6663,510,9427},{7560,510,9400},{8254,510,9410},{9750,510,9400},
            {10800,510,12600},{10800,510,16400}});
    r.wait(600);
    r.require(r.feet.z>16300&&!r.e.Flag(48)&&r.e.Active(307)&&r.e.Flag(38),"Past the crane");
    r.require(r.e.outcome==Play::Events::Outcome::Running,"No scripted victory");
    std::printf("PASS October 2-01 three rescues, four truck waves, still running %.1fs %d shots hp%.0f\n",
                r.tick*r.dt,r.shots,r.p.health);
}

static void rooftop(const std::filesystem::path& maps){
    Play r(maps,"3-01");
    r.walk({{-1200,-200,-5300},{-1200,-200,-4000},{690,2,-970},{700,600,-1350}});
    r.require(r.e.Flag(80)&&r.m.start==1,"Clear entrance and reach first checkpoint");
    r.walk({{4000,600,-1450},{6750,600,-2200},{5850,600,-2650},{5579,800,-4450},
            {4200,800,-4450},{3500,800,-4950},{2100,500,-4950},{2100,500,-5600},
            {3400,200,-5600},{4600,200,-6700},{5800,200,-6650},{7714,200,-6459}});
    r.require(r.m.start==2,"Second checkpoint");
    r.walk({{7714,200,-3449},{7850,500,-2535},{8500,800,-3549},{10600,800,-3855},
            {10400,800,-4640},{10150,800,-4250},{10150,1000,-5150}});
    r.require(r.feet.y>=980,"Climb stair treads");
    r.walk({{10500,1167,-5150},{10990,1260,-5150},{11700,1400,-5230}});
    r.interact(281);
    r.require(r.g.carried==281,"Pick up rooftop casualty");
    r.go({12400,1491,-4800});
    r.wait(1200);
    r.require(r.e.Flag(78),"Reach helicopter pad");
    r.complete("October 3-01");
}

static void firehouse(const std::filesystem::path& maps){
    Play r(maps,"12-01");
    r.walk({{620,440,4040},{-900,440,5530}});
    r.shoot(63);
    r.walk({{-240,440,6097},{383,440,5955}});
    r.go({988,-460,5930},130);
    r.go({1196,-594,5776},80);
    r.walk({{1400,-520,2100},{1200,-520,620},{2500,-520,-800}});
    r.require(r.m.start==1,"First checkpoint");
    r.go({1213,-520,-2220},40);
    r.crouch=true;
    r.wait(15);
    r.interact(132);
    r.require(r.e.Flag(33),"Valve");
    r.crouch=false;
    r.wait(3);
    r.go({1260,-520,-2640},40);
    r.shoot(186);
    r.walk({{1252,-520,-3147},{2015,-280,-2976},{2018,-42,-2617},{2850,-40,-1940},
            {2955,-35,-1519},{3390,-40,-370},{3380,-40,-185}});
    r.require(r.m.start==2,"Second checkpoint");
    r.wait(10);
    r.go({3450,-40,-300});
    r.interact(121);
    r.require(r.e.Flag(67)&&r.g.actors[121].escort,"Free chief");
    r.go({5231,80,2583});
    r.wait(15);
    r.require(r.cues.count(0x0a6ed3b6u)&&r.e.outcome==roll_call::Events::Outcome::Running,
              "Closing dialogue before completion");
    r.wait(255);
    r.complete("October 12-01");
}

int main(int argc,char** argv){
    if(argc<2||argc>3){std::puts("Usage: test_xbe_roll_call_play <roll-call folder> [level]");return 2;}
    std::string level=argc==3?argv[2]:"";
    if(level!=""&&level!="1-01"&&level!="2-01"&&level!="3-01"&&level!="12-01")return 2;
    try{
        if(level.empty()||level=="1-01")warehouse(argv[1]);
        if(level.empty()||level=="2-01")smokeRooms(argv[1]);
        if(level.empty()||level=="3-01")rooftop(argv[1]);
        if(level.empty()||level=="12-01")firehouse(argv[1]);
    }catch(const std::exception& error){
        std::fprintf(stderr,"%s\n",error.what());
        return 1;
    }
}
