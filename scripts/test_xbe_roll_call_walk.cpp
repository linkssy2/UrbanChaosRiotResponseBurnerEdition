#ifdef NDEBUG
#undef NDEBUG
#endif
#include "xbe_roll_call.h"
#include <cassert>
#include <cstdio>

using namespace roll_call;
using Mesh = std::vector<Triangle>;

static void floor(Mesh& m, float x1, float x2, float y, bool ceiling = false) {
    Vec a{x1,y,-1000}, b{x1,y,1000}, c{x2,y,1000}, d{x2,y,-1000};
    if (ceiling) { m.push_back({a,c,b}); m.push_back({a,d,c}); }
    else { m.push_back({a,b,c}); m.push_back({a,c,d}); }
}

static void wall(Mesh& m, float x, float top) {
    Vec a{x,0,-1000}, b{x,0,1000}, c{x,top,1000}, d{x,top,-1000};
    m.push_back({a,b,c}); m.push_back({a,c,d});
}

static void advance(Walker& w, const Mesh& m, float vx, float vz, int frames, bool jump = false) {
    for (int i = 0; i < frames; ++i) w.Step(1.f/60,vx,vz,jump,m);
}

static void synthetic() {
    Walker w;
    Mesh m;
    floor(m,-1000,1000,0); wall(m,100,300);
    w.Reset({0,80,0},m);
    assert(w.feet.y == 0);
    advance(w,m,300,200,60);
    assert(std::abs(w.feet.x-74) < .01f && std::abs(w.feet.z-200) < 1);
    w.Reset({200,0,0},m);
    w.Step(.1f,-1600,0,false,m);
    assert(std::abs(w.feet.x-126) < .01f);
    w.Reset({0,0,0},m);
    advance(w,m,0,0,20,true);
    assert(w.feet.y > 72 && w.feet.y < 80);
    advance(w,m,0,0,60,true);
    assert(w.feet.y == 0);
    floor(m,-1000,1000,200,true);
    w.Reset({0,0,0},m);
    advance(w,m,0,0,4,true);
    assert(w.feet.y <= 24 && w.feet.y >= 23);
    advance(w,m,0,0,30);
    assert(w.feet.y == 0);

    m.clear();
    floor(m,-500,50,0); floor(m,50,200,32); floor(m,200,500,80);
    wall(m,50,32); wall(m,200,80);
    w.Reset({0,-.5f,0},m);
    advance(w,m,250,0,60);
    assert(std::abs(w.feet.x-174) < .01f && w.feet.y == 32);
    advance(w,m,200,0,60,true);
    assert(w.feet.x > 300 && w.feet.y == 80);

    m.clear();
    floor(m,-50,50,0);
    w.Reset({0,0,0},m);
    advance(w,m,300,0,20);
    assert(w.feet.y < 0);
    advance(w,m,0,0,60);
    assert(w.feet.x == 0 && w.feet.y == 0);

    // October 3-01 has thin steps. The underside of the current tread
    // is below the new support, but a real overhead obstruction still blocks.
    m.clear();
    floor(m,-50,200,0);
    floor(m,30,90,10,true);floor(m,30,90,20);
    floor(m,90,200,30,true);floor(m,90,200,40);
    floor(m,145,200,210,true);
    w.Reset({0,0,0},m);
    advance(w,m,180,0,60);
    assert(w.feet.y==40&&w.feet.x>=140&&w.feet.x<145);

    // 2-01 has a 5 cm seam between the last tread and the landing.
    // Crossing slowly or stopping in the seam should retain support.
    m.clear();
    floor(m,-500,500,-167);
    floor(m,5,200,0);floor(m,-200,0,30);
    w.Reset({15,0,0},m);
    advance(w,m,-60,0,12);
    advance(w,m,0,0,30);
    assert(w.feet.y>=0);
    advance(w,m,-60,0,20);
    assert(w.feet.x<0&&w.feet.y==30);
    // A real drop must still take the walker to the lower floor.
    advance(w,m,-300,0,75);
    assert(w.feet.y==-167);
}

// Optional local check on the converter's real collision and starts.
static void check_map(const char* path) {
    Map map;
    const bool loaded = map.Load(path);
    if (!loaded) std::fprintf(stderr, "Failed to load %s\n", path);
    assert(loaded);
    auto& w = map.walker;
    const auto& faces = map.faces;
    for (unsigned i = 0; i < map.starts.size(); ++i) {
        map.Spawn(i);
        const auto& matrix = map.starts[i];
        assert(std::isfinite(map.yaw) && map.start == i);
        const Vec start = w.feet;
        advance(w,faces,0,0,60);
        assert(std::abs(w.feet.y-matrix[13]) < 250 && std::abs(w.feet.y-start.y) < .01f);
        float best = 0;
        for (Vec dir : {Vec{1,0,0},Vec{-1,0,0},Vec{0,0,1},Vec{0,0,-1}}) {
            map.Spawn(i);
            advance(w,faces,dir.x*300,dir.z*300,30);
            const float travel = std::hypot(w.feet.x-start.x,w.feet.z-start.z);
            assert(std::isfinite(w.feet.y) && std::isfinite(travel));
            if (travel > best) best = travel;
        }
        if (best < 100 || best > 200)
            std::fprintf(stderr,"Check %s spawn %u: max travel %.2f cm\n",path,i,best);
        assert(best > 30 && best < 250);
    }
    for(const auto& box:map.boxes){
        map.Spawn(0);
        const Vec center{(box.lo.x+box.hi.x)/2,(box.lo.y+box.hi.y)/2,(box.lo.z+box.hi.z)/2};
        w.Reset(center,faces);
        advance(w,faces,0,0,60);
        const Vec before=w.feet;
        assert(map.CheckRespawn()&&map.start==box.index&&!map.CheckRespawn());
        assert(before.x==w.feet.x&&before.y==w.feet.y&&before.z==w.feet.z);
        w.feet.y=-2000000;
        advance(w,faces,0,0,2);
        const auto& m=map.starts[map.start];
        assert(std::abs(w.feet.x-m[12])<.01f&&std::abs(w.feet.z-m[14])<.01f);
        for(const auto& previous:map.boxes)if(previous.index<map.start){
            w.feet={(previous.lo.x+previous.hi.x)/2,(previous.lo.y+previous.hi.y)/2-88,
                    (previous.lo.z+previous.hi.z)/2};
            assert(!map.CheckRespawn());
        }
    }
    std::printf("Walked %u starts, %u checkpoints on %u triangles: %s\n",map.h.starts,map.h.boxes,map.h.faces,path);
}

int main(int argc,char** argv) {
    synthetic();
    for (int i = 1; i < argc; ++i) check_map(argv[i]);
    return 0;
}
