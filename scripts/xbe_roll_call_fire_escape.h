#pragma once
#include "xbe_roll_call_events.h"
#include <cstddef>

namespace roll_call {
// The deployed flights are absent from static collision. Keep the walk
// surfaces immediately before the door triangles, after the lift support.
struct FireEscape {
    unsigned deployedMask=0;
    size_t added=0;
    bool Sync(const Events& events,std::vector<Triangle>& faces,size_t doorFaces){
        auto deployed=[&](unsigned id,unsigned flag,const char* asset){
            return events.Active(id)&&events.Flag(flag)&&
                   events.entities[id].kind=="AnimatingProp"&&events.entities[id].asset==asset;
        };
        bool hotel=deployed(495,26,R"(Assets_Scene_items\04-01\SIS_Fire_Escape\SIS_Fire_Escape_skin.amf)");
        bool roof=deployed(105,15,R"(Assets_Scene_items\02-01\SIS_Fire_Escape\sis_fire_escape_skin.amf)");
        bool hotelBridge=deployed(340,24,R"(Assets_Scene_items\04-01\SIS_Fire_Ladder\SIS_Fire_Ladder_skin.amf)");
        bool roofBridge=deployed(789,50,R"(Assets_Scene_items\02-01\SIS_Fire_Ladder\SIH_Fire_Ladder_Skin.amf)");
        unsigned mask=unsigned(hotel)|unsigned(roof)<<1|unsigned(hotelBridge)<<2|unsigned(roofBridge)<<3;
        if(mask==deployedMask||doorFaces>faces.size()||added>faces.size()-doorFaces)return false;
        auto end=faces.end()-static_cast<std::ptrdiff_t>(doorFaces);
        faces.erase(end-static_cast<std::ptrdiff_t>(added),end);
        auto base=faces.size();
        auto ramp=[&](Vec a,Vec b,Vec c,Vec d){
            faces.insert(faces.end()-static_cast<std::ptrdiff_t>(doorFaces),{{a,b,c},{a,c,d}});
        };
        if(hotel){
            // 4-01, nodes 113 -> 51. Bridge the 9cm gap to the landing.
            ramp({-11085,0,9020},{-11085,500,9810},{-10948,500,9810},{-10948,0,9020});
            // The second flight has hollow treads. Support the cylinder
            // above their undersides instead of walking into a 5cm ceiling.
            ramp({-11085,500,9000},{-11085,1000,9808},{-10958,1000,9808},{-10958,500,9000});
            // The two landing lips are separated by a 51cm gap, less
            // than a walker's diameter. Support tests sample its centre.
            ramp({-11100,1000,9998},{-11100,982,10054},{-10770,982,10054},{-10770,1000,9998});
        }
        if(roof)ramp({-2730,5,4038},{-2730,5,4308},{-1990,495,4308},{-1990,495,4038});
        if(hotelBridge){
            ramp({-11043,1120,12069},{-11043,1120,12219},{-10272,762,12219},{-10272,762,12069});
            // The rounded lip of the 4-01 landing drops 100 cm in the last
            // 50 cm. Support the walker's footprint where the ladder overlaps it.
            ramp({-11043,1075,12015},{-11043,1120,12069},{-10984,1093,12069},{-10984,1075,12015});
        }
        if(roofBridge)ramp({-660,1580,2978},{-660,1580,3128},{231,1834,3128},{231,1834,2978});
        added=faces.size()-base;
        deployedMask=mask;
        return true;
    }
};
}
