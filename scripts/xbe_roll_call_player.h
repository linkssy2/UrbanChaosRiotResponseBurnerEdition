#pragma once

#include <array>
#include <cmath>

namespace roll_call {

// Inputs are levels. Crouch, swap, reload and semi-auto fire use rising edges.
struct PlayerInput {
    bool fire=false, aim=false, reload=false, shield=false, crouch=false, swap=false;
};

struct Player {
    // Public IDs match October TestWeapon's WeaponType list (ELF file 0x493f50).
    // May's inventory uses different profile indices, normalized here.
    enum : unsigned { Pistol=1, Taser=2, Rifle=3, Shotgun=4, MachinePistol=5,
                      Bat=7, Cleaver=8, Molotov=10, PipeBomb=11, CS=12, Riot=13 };
    unsigned weapon=Pistol, ammo=13, capacity=13, pellets=1;
    float health=100, shot_damage=25, zoom=1, recoil=0, flash=0, hurt=0;
    float fireAge=10;
    float hurtX=0,hurtZ=0;
    float grenadeFuse=3;
    bool primed=false;
    bool crouched=false, aim=false, shield=false, reloading=false, melee=false, thrown=false;
    enum class ReloadSound { None, Load, Cock };
    ReloadSound reloadSound=ReloadSound::None;

    bool Raising() const {return reloading&&raising;}
    float ReloadAge() const {
        if(Raising())return RaiseDuration()-reloadTime;
        // October's shotgun is below the camera from .52s to 1.09s.
        // Hold there for extra shells, preserving the final pump speed.
        if(!isMay&&weapon==Shotgun&&reloading){
            float left=reloadTime+.2f*(float(capacity)-float(ammo)-1);
            return std::fmin(reloadElapsed,std::fmax(.8f,profile.reload-left));
        }
        return reloadElapsed;
    }
    float ReloadFrame() const {
        // The two May clips include the last key. Hold that pose during loading.
        float t=raising?1.f-reloadTime/RaiseDuration():reloadElapsed/.4f;
        return 3.f*std::fmin(1.f,std::fmax(0.f,t));
    }

    void Reset(bool may){
        *this=Player{};
        isMay=may;
        Select(Pistol);
    }

    // Pickups replace the long gun/tool, retaining the sidearm and its magazine.
    bool Equip(unsigned id){
        if(health<=0||!ProfileFor(id).valid)return false;
        // Taking another grenade from a rack replenishes it. Swapping does not.
        if(id>=Molotov)owned[id]=false;
        if(id==weapon){
            if(thrown)ammo=capacity;
            return true;
        }
        if(id!=Pistol)secondary=id;
        Select(id);
        return true;
    }

    // Health and hit responses use a normalized 0..100 scale. The caller
    // checks hit direction/visibility and marks unblockable hits as nonfrontal.
    bool Damage(float amount,bool frontal=true){
        if(!std::isfinite(amount)||amount<=0||health<=0)return false;
        if(shield&&frontal)return false;
        hurt=1;
        hurtX=hurtZ=0;
        health=std::fmax(0.f,health-amount);
        if(!health){
            aim=shield=reloading=false;
            flash=recoil=0;
            fireAge=10;
            zoom=1;
        }
        return true;
    }

    // One action per tick. Geometry and enemy reactions are owned by the map.
    bool Tick(float dt,const PlayerInput& in){
        reloadSound=ReloadSound::None;
        if(!(dt>0)||!std::isfinite(dt)||health<=0)return false;
        dt=std::fmin(dt,.1f);
        const auto old=previous;
        previous=in;
        hurt=std::fmax(0.f,hurt-dt*3);
        flash=std::fmax(0.f,flash-dt*18);
        recoil=std::fmax(0.f,recoil-dt*6);
        fireAge=std::fmin(10.f,fireAge+dt);
        if(in.crouch&&!old.crouch)crouched=!crouched;
        shield=in.shield;
        if(shield){reloading=primed=false;fireAge=10;}
        if(in.swap&&!old.swap&&!shield&&secondary){
            Select(weapon==Pistol?secondary:Pistol);
            return false;
        }
        const bool pressed=in.fire&&!old.fire;
        bool firing=pressed||(in.fire&&(weapon==Rifle||weapon==MachinePistol));
        // Retain fractional overrun during a held burst, not after idling.
        cooldown-=dt;
        if(!in.fire||!old.fire||shield||reloading)cooldown=std::fmax(0.f,cooldown);
        if(reloading){
            if(isMay)MayReload(dt,pressed);
            else if(weapon==Shotgun&&ammo&&pressed)reloading=false;
            else{
                reloadElapsed+=dt;
                reloadTime-=dt;
                if(reloadTime<=.00001f){
                    ammo=weapon==Shotgun?ammo+1:capacity;
                    reloading=ammo<capacity;
                    reloadTime+=.2f;
                }
            }
        }
        if(!shield&&!reloading&&!melee&&!thrown&&ammo<capacity&&
           ((in.reload&&!old.reload)||(!ammo&&firing))){
            fireAge=10;
            reloadElapsed=0;
            raising=false;
            reloadTime=profile.reload;
            if(isMay){
                if(weapon!=Shotgun)reloadTime-=RaiseDuration();
            }else reloadSound=ReloadSound::Load;
            reloading=true;
        }
        aim=in.aim&&!shield&&!reloading&&!melee&&!thrown;
        // Partial zoom starts at 45 degrees from a 53 degree camera.
        const float target=aim?1.2039f:1.f;
        zoom+=(target-zoom)*std::fmin(1.f,dt*8);
        // October 0x1ef4b8/0x1ef564 and 0x231ccc. Holding the trigger
        // consumes the three-second fuse until the automatic release.
        if(weapon>=PipeBomb){
            if(pressed&&ammo&&!shield&&cooldown<=.00001f){
                grenadeFuse=3;
                primed=true;
            }
            if(primed&&in.fire)grenadeFuse=std::fmax(.5f,grenadeFuse-dt);
            firing=primed&&(!in.fire||grenadeFuse<=.50002f);
            if(firing)primed=false;
        }
        if(!firing||shield||reloading||cooldown>.00001f||(!melee&&!ammo))return false;
        cooldown=std::fmax(0.f,profile.interval+std::fmin(0.f,cooldown));
        if(!melee)--ammo;
        if(!melee&&!thrown){
            flash=1;
            fireAge=0;
            recoil=std::fmin(1.f,recoil+profile.kick);
        }
        return true;
    }

private:
    struct Profile {
        bool valid;
        unsigned magazine;
        float interval, reload, kick, damage;
    };
    Profile ProfileFor(unsigned id) const {
        // SPProfiles fire delays and upgrade-slot-zero magazine capacities
        // (May 0x111120/0x10d9b8, October 0x152b00/0x14f578). October SKTP
        // clip lengths supply reload, melee and throw timings. May uses the
        // lower/raise clips with the 1s reload phase and .2s shell repeat.
        // Bullet::InitBullet tables at May 0x56d2a0 and October 0x581aa0.
        // Base Character HP is 400 on both discs, normalized here to 100.
        // Kick, melee and blast strengths are presentation/gameplay estimates.
        switch(id){
        case Pistol:return {true,isMay?8u:13u,1.f/16,isMay?1.8f:2.6f,.45f,25};
        case Rifle:return {true,30,isMay?1.f/12:1.f/8,isMay?1.8f:2.275f,.33f,25};
        case Shotgun:return {true,6,.25f,isMay?.6f:1.716667f,1,7.5f};
        case MachinePistol:return {true,30,isMay?1.f/15:1.f/20,isMay?1.8f:1.916667f,.25f,isMay?20.f:20.3f/4};
        }
        if(isMay)return {};
        switch(id){
        case Taser:return {true,5,1.f/16,3,.2f,5};
        case Bat:return {true,0,1.28f,0,0,40};
        case Cleaver:return {true,0,.92f,0,0,45};
        case Molotov:return {true,1,1.233333f,0,0,60};
        case PipeBomb:return {true,1,1.233333f,0,0,100};
        case CS:return {true,1,1.233333f,0,0,0};
        case Riot:return {true,1,1.24f,0,0,10};
        default:return {};
        }
    }

    bool isMay=false;
    Profile profile=ProfileFor(Pistol);
    PlayerInput previous{};
    float reloadTime=0,reloadElapsed=0,cooldown=0;
    bool raising=false;
    float RaiseDuration() const {return weapon==Shotgun?.6f:.4f;}

    // May ControlsProcess_WeaponReload (0x1e9c78). The magazine changes
    // before the weapon comes back up. A shotgun interrupt consumes fire.
    void MayReload(float dt,bool pressed){
        constexpr float eps=.00001f;
        reloadTime-=dt;
        if(raising){
            if(reloadTime<=eps)reloading=false;
            return;
        }
        const float before=reloadElapsed;
        reloadElapsed+=dt;
        if(weapon==Shotgun){
            if(reloadElapsed+eps<.4f)return;
            if(pressed&&ammo){
                raising=true;
                reloadTime=RaiseDuration();
                return;
            }
            if(before+eps<.4f)reloadSound=ReloadSound::Load;
            if(reloadTime>eps)return;
            if(++ammo<capacity){
                reloadTime+=.2f;
                reloadSound=ReloadSound::Load;
                return;
            }
        }else{
            if(before+eps<.8f&&reloadElapsed+eps>=.8f)reloadSound=ReloadSound::Load;
            if(reloadTime>eps)return;
            ammo=capacity;
            if(weapon==Pistol)reloadSound=ReloadSound::Cock;
        }
        raising=true;
        reloadTime+=RaiseDuration();
    }
    unsigned secondary=0;
    std::array<unsigned,Riot+1> magazines{};
    std::array<bool,Riot+1> owned{};

    void Select(unsigned id){
        if(weapon!=id){
            magazines[weapon]=ammo;
            owned[weapon]=true;
        }
        weapon=id;
        profile=ProfileFor(id);
        capacity=profile.magazine;
        ammo=owned[id]?magazines[id]:capacity;
        shot_damage=profile.damage;
        pellets=id==Shotgun?20:1; // Mainplayer::MakeBullet, May 0x21d55c and October 0x231134.
        melee=id==Bat||id==Cleaver;
        thrown=id>=Molotov;
        primed=false;grenadeFuse=3;
        aim=shield=reloading=false;
        flash=recoil=0;
        fireAge=10;
        zoom=1;
    }
};
}
