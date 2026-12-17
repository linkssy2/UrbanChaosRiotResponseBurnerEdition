#ifdef NDEBUG
#undef NDEBUG
#endif
#include "xbe_roll_call_player.h"
#include <cassert>
#include <cstdio>
#include <limits>

using namespace roll_call;

static unsigned run(Player& p,PlayerInput input,int frames,int fps=60){
    unsigned attacks=0;
    while(frames-->0)attacks+=p.Tick(1.f/fps,input);
    return attacks;
}

static void firearms(bool may){
    Player p;
    p.Reset(may);
    const unsigned rounds=may?8:13;
    PlayerInput fire,load,swap;
    fire.fire=load.reload=swap.swap=true;
    assert(p.weapon==Player::Pistol&&p.ammo==rounds&&p.capacity==rounds);
    assert(run(p,fire,1)==1&&p.flash>0&&p.recoil>0);
    assert(run(p,fire,60)==0&&p.ammo==rounds-1&&p.flash==0&&p.recoil==0);
    assert(p.Equip(Player::Pistol)&&p.ammo==rounds-1);
    assert(p.Equip(Player::Shotgun)&&p.ammo==6&&p.pellets==20&&p.shot_damage==7.5f);
    run(p,{},1);
    assert(run(p,fire,1)==1);
    run(p,{},16);
    assert(run(p,fire,1)==1&&p.ammo==4);
    run(p,load,1);
    assert(p.reloading);
    for(int i=0;i<150&&p.ammo==4;++i)run(p,{},1);
    assert(p.ammo==5&&p.reloading);
    if(may){
        assert(!run(p,fire,1)&&p.Raising()&&p.ammo==5);
        assert(!run(p,fire,35)&&p.reloading);
        run(p,{},1);
    }
    assert(run(p,fire,1)==1&&!p.reloading&&p.ammo==4);
    run(p,load,1);
    run(p,{},180);
    assert(!p.reloading&&p.ammo==6);
    run(p,swap,5);
    assert(p.weapon==Player::Pistol&&p.ammo==rounds-1);
    run(p,{},1);
    for(unsigned i=1;i<rounds;++i){
        assert(run(p,fire,1)==1);
        run(p,{},6);
    }
    assert(!p.ammo&&run(p,fire,1)==0&&p.reloading);
    assert(run(p,fire,180)==0&&!p.reloading&&p.ammo==rounds);

    for(int fps:{30,60,120,144}){
        p.Reset(may);
        assert(p.Equip(Player::Rifle)&&p.capacity==30);
        assert(p.pellets==1&&p.shot_damage==25);
        assert(run(p,fire,fps,fps)==(may?12u:8u));
        assert(p.ammo==(may?18u:22u));
        p.Reset(may);
        assert(p.Equip(Player::MachinePistol)&&p.capacity==30);
        assert(p.shot_damage==(may?20.f:20.3f/4));
        assert(run(p,fire,fps,fps)==(may?15u:20u));
    }
}

static void mayReload(){
    Player p;
    PlayerInput load,fire,shield;
    load.reload=fire.fire=shield.shield=true;
    for(int fps:{30,60,120,144}){
        p.Reset(true);
        assert(run(p,fire,1,fps)&&p.ammo==7);
        run(p,load,1,fps);
        int loads=0,cocks=0;
        for(int n=1;n<=2*fps;++n){
            assert(!run(p,load,1,fps));
            const float t=float(n)/fps;
            if(p.reloadSound==Player::ReloadSound::Load){++loads;assert(t>=.8f&&t<.8f+1.f/fps);}
            if(p.reloadSound==Player::ReloadSound::Cock){++cocks;assert(t>=1.4f&&t<1.4f+1.f/fps);}
            assert(p.ammo==(t<1.4f?7u:8u)&&p.reloading==(t<1.8f));
            assert(p.Raising()==(t>=1.4f&&t<1.8f));
            if(t>=.41f&&t<1.4f)assert(p.ReloadFrame()==3);
        }
        assert(loads==1&&cocks==1);
        assert(p.Equip(Player::Shotgun));
        p.ammo=3;
        // Release the reload button left down at the end of the pistol test.
        run(p,{},1,fps);run(p,load,1,fps);
        loads=0;
        for(int n=1;n<=2*fps;++n){
            run(p,{},1,fps);
            if(p.reloadSound==Player::ReloadSound::Load)++loads;
            assert(p.reloading==(float(n)/fps<1.6f));
        }
        assert(loads==3&&p.ammo==6);
        p.ammo=4;run(p,load,1,fps);run(p,{},fps/2,fps);
        assert(!run(p,fire,1,fps)&&p.Raising()&&p.ammo==4);
        run(p,shield,1,fps);
        assert(!p.reloading&&!p.Raising()&&p.ammo==4);
    }
}

static void weaponClipClocks(){
    PlayerInput fire{},load{},guard{};
    fire.fire=load.reload=guard.shield=true;
    for(int fps:{30,60,120,144}){
        for(bool may:{true,false}){
            Player p;
            p.Reset(may);
            assert(p.fireAge>=10&&run(p,fire,1,fps)&&p.fireAge==0);
            run(p,{},fps/2,fps);
            assert(std::abs(p.fireAge-.5f)<.0001f);
            assert(run(p,fire,1,fps)&&p.fireAge==0);
            run(p,load,1,fps);
            assert(p.reloading&&p.fireAge>=10&&p.ReloadAge()==0);
            run(p,{},fps/2,fps);
            assert(std::abs(p.ReloadAge()-.5f)<.0001f);
            run(p,guard,1,fps);
            assert(!p.reloading&&p.fireAge>=10);
            run(p,{},1,fps);
            assert(run(p,fire,1,fps)&&p.Equip(Player::Rifle)&&p.fireAge>=10);
        }
        Player p;
        p.Reset(false);
        assert(p.Equip(Player::Shotgun));
        p.ammo=2;
        run(p,load,1,fps);
        for(int n=1;n<=2*fps;++n){
            run(p,{},1,fps);
            const float t=float(n)/fps;
            const float expected=std::fmin(t,std::fmax(.8f,t-.6f));
            assert(p.reloading&&std::abs(p.ReloadAge()-expected)<.0001f);
        }
        assert(run(p,fire,1,fps)&&!p.reloading&&p.fireAge==0);
    }
}

static void controls(){
    Player p;
    PlayerInput input;
    input.crouch=input.aim=true;
    run(p,input,20);
    assert(p.crouched&&p.aim&&p.zoom>1.1f);
    input.shield=input.fire=true;
    assert(!run(p,input,30)&&p.shield&&!p.aim&&p.zoom<1.01f);
    assert(!p.Damage(15)&&p.health==100);
    assert(p.Damage(15,false)&&p.health==85&&p.hurt>0);
    run(p,{},1);
    input={};
    input.crouch=true;
    run(p,input,1);
    assert(!p.crouched&&!p.shield);
    assert(!p.Damage(-10)&&!p.Damage(std::numeric_limits<float>::infinity()));
    assert(!p.Damage(std::numeric_limits<float>::quiet_NaN())&&p.health==85);
    assert(p.Damage(200)&&!p.health&&!p.Equip(Player::Bat));
    input.fire=true;
    assert(!run(p,input,60)&&!p.Damage(1));
    p.Reset(true);
    assert(p.health==100&&!p.crouched&&p.zoom==1);
    assert(!p.Tick(std::numeric_limits<float>::quiet_NaN(),input));
    assert(!p.Tick(0,input)&&!p.Tick(-1,input)&&!p.crouched);
    assert(run(p,input,1)&&p.crouched);
}

static void pickups(){
    Player p;
    PlayerInput fire,swap,load;
    fire.fire=swap.swap=load.reload=true;
    for(unsigned id:{0u,6u,9u,14u,~0u})assert(!p.Equip(id)&&p.weapon==Player::Pistol);
    for(unsigned id:{2,7,8,10,11,12,13}){
        p.Reset(true);assert(!p.Equip(id));
        p.Reset(false);assert(p.Equip(id)&&p.weapon==id);
        if(id>=Player::PipeBomb){
            assert(!run(p,fire,1)&&p.primed&&p.ammo==1);
            assert(run(p,{},1)&&!p.primed&&!p.ammo);
        }else assert(run(p,fire,1)==1&&p.weapon==id);
        if(id==2){assert(p.capacity==5&&p.ammo==4);continue;}
        assert(!p.flash&&p.melee==(id<10)&&p.thrown==(id>=10));
        run(p,load,1);
        assert(!p.reloading);
        run(p,{},90);
        assert(run(p,fire,1)==unsigned(p.melee));
        run(p,swap,1);assert(p.weapon==Player::Pistol);
        run(p,{},1);run(p,swap,1);assert(p.weapon==id&&!p.ammo);
        if(p.thrown)assert(p.Equip(id)&&p.ammo==1);
    }
}

static void grenades(){
    Player p;
    PlayerInput fire,guard;
    fire.fire=guard.shield=true;
    for(int fps:{30,60,120,144}){
        p.Reset(false);
        assert(p.Equip(Player::Riot));
        assert(!run(p,fire,fps,fps)&&p.primed);
        assert(run(p,{},1,fps)&&std::abs(p.grenadeFuse-2)<.0001f);
        p.Reset(false);
        assert(p.Equip(Player::CS));
        assert(!run(p,fire,5*fps/2-1,fps));
        assert(run(p,fire,1,fps)&&std::abs(p.grenadeFuse-.5f)<.0001f);
        assert(!run(p,fire,fps,fps)&&!p.primed&&!p.ammo);
    }
    p.Reset(false);
    assert(p.Equip(Player::PipeBomb));
    assert(!run(p,fire,10)&&!run(p,guard,1)&&!run(p,{},1)&&!p.primed&&p.ammo);
}

int main(){
    firearms(true);firearms(false);mayReload();weaponClipClocks();controls();pickups();grenades();
    std::puts("PASS May and October weapon rates, reloads, swaps, shield, damage and TestWeapon IDs");
}
