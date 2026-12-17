#pragma once

#include <cmath>
#include <vector>

namespace roll_call {
struct Vec { float x, y, z; };
struct Triangle { Vec a, b, c; };

// Y-up centimetres, in the same coordinates as the converted render mesh.
struct Walker {
    Vec feet{};
    float height=176;
    bool CanStand() const {return feet.y+176<=Ceiling(feet,feet.y);}
    void SetRespawn(Vec origin){spawn=origin;}
    void CollisionChanged(const std::vector<Triangle>& faces){Refresh(faces);}

    void Reset(Vec origin, const std::vector<Triangle>& faces) {
        feet = origin;
        height=176;
        Refresh(faces);
        // Arena starts float above the floor. Some checkpoints sit just below it.
        const float floor = Support(origin, origin.y + step);
        grounded = floor > bottom;
        if (grounded) feet.y = floor;
        spawn = feet;
        vy = 0;
        jumpHeld = false;
        voidY = spawn.y;
        for (const auto& t : faces)
            for (float y : {t.a.y, t.b.y, t.c.y})
                if (y < voidY) voidY = y;
        voidY -= 300;
    }

    void Step(float dt, float vx, float vz, bool jump, const std::vector<Triangle>& faces) {
        if (!(dt > 0) || !std::isfinite(dt) || !std::isfinite(vx) || !std::isfinite(vz)) return;
        if (jump && !jumpHeld && grounded) {
            vy = 470;
            grounded = false;
        }
        jumpHeld = jump;
        // Keep each sweep much shorter than the radius, even on a slow frame.
        if (dt > .1f) dt = .1f;
        const float speed = std::hypot(vx, vz);
        if (speed > 1600) { vx *= 1600/speed; vz *= 1600/speed; }
        const int steps = static_cast<int>(std::ceil(dt * std::fmax(120.f, std::hypot(vx, vz)/8)));
        const float h = dt / steps;
        for (int i = 0; i < steps; ++i) {
            if (std::abs(feet.x-anchor.x) > 128 || std::abs(feet.z-anchor.z) > 128)
                Refresh(faces);
            Vec next{feet.x + vx*h, feet.y, feet.z + vz*h};
            if (vx || vz) {
                for (int pass = 0; pass < 3; ++pass) {
                    bool changed = false;
                    for (const auto& t : walls) changed |= Slide(t, next);
                    if (!changed) break;
                }
            }
            float floor = Support(next, feet.y + (grounded ? step : .1f));
            if (grounded && floor < feet.y-step) floor = SeamSupport(next,floor);
            // A thin stair tread has a downward-facing underside below
            // its valid support. Check headroom above the chosen step.
            const float ceiling = Ceiling(next, grounded?std::fmax(feet.y,floor):feet.y);
            if (grounded && floor >= feet.y-step) {
                if (floor+height <= ceiling) { next.y = floor; feet = next; }
                continue;
            }
            grounded = false;
            const float old = vy;
            vy = std::fmax(vy-1400*h, -1200.f);
            next.y += (old+vy)*.5f*h;
            if (vy > 0 && next.y+height >= ceiling) {
                next.y = std::fmax(feet.y, ceiling-height);
                vy = 0;
            }
            if (vy <= 0 && next.y <= floor) {
                next.y = floor;
                vy = 0;
                grounded = true;
            }
            feet = next;
            if (feet.y < voidY) {
                Reset(spawn, faces);
                jumpHeld = jump;
                return;
            }
        }
    }

private:
    static constexpr float radius = 26, step = 36, bottom = -1.e8f;
    struct Surface { Triangle t; Vec normal; };
    std::vector<Surface> floors, ceilings;
    std::vector<Triangle> walls;
    Vec anchor{}, spawn{};
    float vy = 0, voidY = -300;
    bool grounded = false, jumpHeld = false;

    // Rebuild a small local contact set only when leaving its inner square.
    void Refresh(const std::vector<Triangle>& faces) {
        anchor = feet;
        floors.clear(); ceilings.clear(); walls.clear();
        for (const auto& t : faces) {
            const auto& a = t.a; const auto& b = t.b; const auto& c = t.c;
            if ((a.x < feet.x-200 && b.x < feet.x-200 && c.x < feet.x-200) ||
                (a.x > feet.x+200 && b.x > feet.x+200 && c.x > feet.x+200) ||
                (a.z < feet.z-200 && b.z < feet.z-200 && c.z < feet.z-200) ||
                (a.z > feet.z+200 && b.z > feet.z+200 && c.z > feet.z+200)) continue;
            const Vec u{b.x-a.x,b.y-a.y,b.z-a.z}, v{c.x-a.x,c.y-a.y,c.z-a.z};
            const Vec n{u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x};
            const float flat = n.x*n.x+n.z*n.z;
            if (flat+n.y*n.y < .0001f) continue;
            // The May stair ramps rise 1.002 and 1.03 cm per cm of run.
            // Allow the small excess above 45 degrees on upward faces.
            if (n.y*n.y*(n.y>0?1.1f:1.f) >= flat) (n.y > 0 ? floors : ceilings).push_back({t,n});
            else walls.push_back(t);
        }
    }

    static bool PlaneY(const Surface& s, Vec p, float& y) {
        const auto side = [&](Vec a, Vec b) {
            const float v = (b.z-a.z)*(p.x-a.x) - (b.x-a.x)*(p.z-a.z);
            return s.normal.y > 0 ? v >= -.01f : v <= .01f;
        };
        const auto& t = s.t;
        if (!side(t.a,t.b) || !side(t.b,t.c) || !side(t.c,t.a)) return false;
        y = t.a.y - ((p.x-t.a.x)*s.normal.x + (p.z-t.a.z)*s.normal.z)/s.normal.y;
        return true;
    }
    float Support(Vec p, float limit) const {
        float best = bottom, y;
        for (const auto& s : floors)
            if (PlaneY(s,p,y) && y <= limit && y > best) best = y;
        return best;
    }
    float SeamSupport(Vec p, float fallback) const {
        // 2-01's last tread ends 5 cm short of the landing. Only bridge
        // a seam with walkable support on both sides, never an open edge.
        for (Vec d : {Vec{6,0,0},Vec{0,0,6}}) {
            const float a=Support({p.x-d.x,p.y,p.z-d.z},p.y+step);
            if (a<p.y-step) continue;
            const float b=Support({p.x+d.x,p.y,p.z+d.z},p.y+step);
            if (b>=p.y-step && std::abs(a-b)<=step) return std::fmax(a,b);
        }
        return fallback;
    }
    float Ceiling(Vec p, float low) const {
        float best = -bottom, y;
        for (const auto& s : ceilings)
            if (PlaneY(s,p,y) && y > low+.1f && y < best) best = y;
        return best;
    }

    bool Slide(const Triangle& t, Vec& p) const {
        const float lo = feet.y + (grounded ? step : 1), hi = feet.y + height;
        if ((t.a.y <= lo && t.b.y <= lo && t.c.y <= lo) ||
            (t.a.y >= hi && t.b.y >= hi && t.c.y >= hi)) return false;
        // Clip the wall triangle to the player's vertical span, then resolve
        // the cylinder against the closest projected edge of that polygon.
        Vec polygon[6];
        int count = 0;
        const auto edge = [&](Vec a, Vec b) {
            if (a.y >= lo && a.y <= hi) polygon[count++] = a;
            const auto cut = [&](float y) {
                if ((a.y < y && b.y > y) || (a.y > y && b.y < y)) {
                    const float q = (y-a.y)/(b.y-a.y);
                    polygon[count++] = {a.x+(b.x-a.x)*q,y,a.z+(b.z-a.z)*q};
                }
            };
            if (a.y < b.y) { cut(lo); cut(hi); } else { cut(hi); cut(lo); }
        };
        edge(t.a,t.b); edge(t.b,t.c); edge(t.c,t.a);
        float best = radius*radius, dx = 0, dz = 0;
        for (int i = 0, j = count-1; i < count; j = i++) {
            const Vec a = polygon[j], b = polygon[i];
            const float x = b.x-a.x, z = b.z-a.z, len = x*x+z*z;
            const float u = len > 0 ? std::fmin(1.f,std::fmax(0.f,((p.x-a.x)*x+(p.z-a.z)*z)/len)) : 0;
            const float rx = (p.x-a.x)-u*x, rz = (p.z-a.z)-u*z;
            const float dist = rx*rx+rz*rz;
            if (dist < best) { best = dist; dx = rx; dz = rz; }
        }
        if (best >= radius*radius) return false;
        if (best < .00001f) { p.x = feet.x; p.z = feet.z; return true; }
        const float push = radius/std::sqrt(best)-1;
        p.x += dx*push;
        p.z += dz*push;
        return true;
    }
};
} // namespace roll_call
