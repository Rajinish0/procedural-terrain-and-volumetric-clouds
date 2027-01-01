#include "targets.h"
#include "engine_consts.h"
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <iostream>

using V = glm::vec3;
using glm::vec2;

namespace {
    constexpr float HALF = Village::Stand::HALF, WIDE = 0.10f; // of the board
    constexpr float WALL = 0.0035f; // of a bottle

    // from the bottom up: radius and height. Wine, beer, and a flat one for the strong stuff
    struct Ring{ float r, y; };
    const std::vector<Ring> OUTLINES[Targets::BOTTLES] = {
        {{0.030f, 0.0f}, {0.038f, 0.006f}, {0.0385f, 0.10f}, {0.0385f, 0.175f}, {0.034f, 0.200f}, {0.021f, 0.222f}, {0.0150f, 0.240f}, {0.0140f, 0.285f}, {0.0165f, 0.288f}, {0.0165f, 0.300f}},
        {{0.028f, 0.0f}, {0.033f, 0.005f}, {0.0335f, 0.08f}, {0.0335f, 0.130f}, {0.029f, 0.155f}, {0.020f, 0.180f}, {0.0140f, 0.205f}, {0.0125f, 0.222f}, {0.0150f, 0.225f}, {0.0150f, 0.234f}},
        {{0.040f, 0.0f}, {0.046f, 0.006f}, {0.0465f, 0.07f}, {0.0465f, 0.115f}, {0.040f, 0.138f}, {0.022f, 0.152f}, {0.0160f, 0.164f}, {0.0155f, 0.185f}, {0.0185f, 0.188f}, {0.0185f, 0.200f}}};
    const V GLASSES[] = {{0.060f, 0.200f, 0.075f}, {0.230f, 0.095f, 0.020f}, {0.420f, 0.560f, 0.540f}, {0.045f, 0.150f, 0.100f}, {0.300f, 0.150f, 0.035f}};
    const V LABELS[] = {{0.52f, 0.085f, 0.045f}, {0.08f, 0.20f, 0.36f}, {0.62f, 0.43f, 0.10f}, {0.10f, 0.28f, 0.14f}, {0.55f, 0.50f, 0.40f}};

    Ring outline(int shape, float v){
        const std::vector<Ring>& o = OUTLINES[shape];
        const float t = v * (o.size() - 1);
        const int i = std::min((int)t, (int)o.size() - 2);
        return {glm::mix(o[i].r, o[i + 1].r, t - i), glm::mix(o[i].y, o[i + 1].y, t - i)};
    }

    float approach(float rate, float dt){ return 1.0f - std::exp(-rate * dt); }

    // right is along, up, and out
    glm::mat4 basisOf(const Targets::Stand& s, V at){
        return glm::mat4(glm::vec4(s.along.x, 0.0f, s.along.y, 0.0f), glm::vec4(0.0f, 1.0f, 0.0f, 0.0f), glm::vec4(s.out.x, 0.0f, s.out.y, 0.0f), glm::vec4(at, 1.0f));
    }

    // where a ray enters a box, or -1
    float enter(V start, V dir, V lo, V hi, float furthest){
        float in = 0.0f, out = furthest;
        for (int a = 0; a < 3; ++a){
            const float d = std::fabs(dir[a]) < 1e-6f ? 1e-6f : dir[a], t0 = (lo[a] - start[a]) / d, t1 = (hi[a] - start[a]) / d;
            in = std::max(in, std::min(t0, t1));
            out = std::min(out, std::max(t0, t1));
        }
        return in < out ? in : -1.0f;
    }

    void turnBy(glm::quat& q, V spin, float dt){
        const float angle = glm::length(spin) * dt;
        if (angle > 1e-6f) q = glm::normalize(glm::angleAxis(angle, glm::normalize(spin)) * q);
    }
}

float Targets::heightOf(const Thing& t){ return t.kind == CAN ? CAN_HEIGHT : OUTLINES[t.shape].back().y; }
float Targets::radiusOf(const Thing& t){ return t.kind == CAN ? CAN_RADIUS : OUTLINES[t.shape][2].r; }

// ------------------------------------------------------------------------- the fences

std::unique_ptr<Targets::Stand> Targets::build(std::pair<int, int> cell, const Village::Stand& plan) const{
    auto stand = std::make_unique<Stand>();
    Stand& s = *stand;
    s.cell = cell;
    s.along = plan.along;
    s.out = plan.out;
    // level, and high enough everywhere
    float highest = -1e9f;
    for (float x = -HALF; x <= HALF + 0.01f; x += 0.4f) highest = std::max(highest, world.ground(plan.position + s.along * x));
    const float middle = world.ground(plan.position);
    s.middle = V(plan.position.x, glm::mix(middle, highest, 0.6f) + TOP, plan.position.y);

    std::mt19937 dice((unsigned)cell.first * 40503u ^ (unsigned)cell.second * 65599u);
    auto random = [&](float a, float b){ return a + (b - a) * (float)(dice() >> 8) / 16777216.0f; };
    // Right is along, up, and out. It is mirrored when these three are not right-handed
    const V x(s.along.x, 0.0f, s.along.y), z(s.out.x, 0.0f, s.out.y);
    auto timber = [&](V lo, V hi, float lean, V color){
        s.boxes.push_back({lo, hi});
        // the ends are a little higher or lower, no two of them are the same
        const size_t first = s.mesh.getVertices().size();
        s.mesh.box(lo, hi, color * random(0.80f, 1.15f), WOOD);
        for (size_t i = first; i < s.mesh.getVertices().size(); ++i){
            ShapeMesh::Vertex& v = s.mesh.getVertices()[i];
            v.position.y += lean * v.position.x / HALF;
        }
    };
    const V wood(0.215f, 0.165f, 0.115f);
    timber({-HALF, -0.045f, -WIDE}, {HALF, 0.0f, WIDE}, 0.0f, wood);
    timber({-HALF - 0.12f, -0.42f, -0.115f}, {HALF + 0.09f, -0.29f, -0.075f}, 0.022f, wood * 0.9f);
    timber({-HALF - 0.07f, -0.78f, -0.115f}, {HALF + 0.14f, -0.66f, -0.075f}, -0.028f, wood * 0.9f);
    for (float at : {-HALF + 0.22f, 0.0f, HALF - 0.22f}){
        const float ground = world.ground(plan.position + s.along * at) - s.middle.y;
        timber({at - 0.06f, ground - 0.3f, -0.074f}, {at + 0.06f, -0.046f, 0.05f}, 0.0f, wood * 0.75f);
    }

    // --- the lanterns stand on posts, two of them at the ends of the fence
    auto local = [&](vec2 p){ const vec2 to = p - plan.position; return vec2(glm::dot(to, s.along), glm::dot(to, s.out)); };
    auto lantern = [&](vec2 p, float height){
        const vec2 at = local(p);
        const float ground = world.ground(p) - s.middle.y, top = ground + height;
        timber({at.x - 0.055f, ground - 0.3f, at.y - 0.055f}, {at.x + 0.055f, top - 0.035f, at.y + 0.055f}, 0.0f, wood * 0.75f);
        timber({at.x - 0.125f, top - 0.035f, at.y - 0.125f}, {at.x + 0.125f, top, at.y + 0.125f}, 0.0f, wood);
        Lantern l;
        l.foot = V(p.x, s.middle.y + top, p.y);
        l.turn = random(0.0f, 6.28f);
        s.lanterns.push_back(l);
    };
    for (float side : {-1.0f, 1.0f}) lantern(plan.position + s.along * side * (HALF + 0.42f), 1.62f);
    for (vec2 p : plan.lamps) lantern(p, 1.70f);

    // --- the plates
    for (const Village::Stand::Plate& q : plan.plates){
        Plate p;
        const float ground = world.ground(q.position);
        p.foot = V(q.position.x, ground, q.position.y);
        p.height = q.height;
        p.hangs = q.hangs;
        // on a slope it lies down earlier or later
        p.lies = glm::clamp(glm::half_pi<float>() - std::atan((world.ground(q.position + s.out * (q.height + PLATE)) - ground) / (q.height + PLATE)) - 0.03f, 0.9f, 2.1f);
        if (p.hangs){
            const vec2 at = local(q.position);
            const float below = ground - s.middle.y;
            for (float side : {-1.0f, 1.0f}){
                const vec2 foot = q.position + s.along * side * 0.62f;
                timber({at.x + side * 0.62f - 0.05f, world.ground(foot) - s.middle.y - 0.3f, at.y - 0.05f}, {at.x + side * 0.62f + 0.05f, below + BEAM + 0.10f, at.y + 0.05f}, 0.0f, wood * 0.75f);
            }
            timber({at.x - 0.80f, below + BEAM, at.y - 0.045f}, {at.x + 0.80f, below + BEAM + 0.09f, at.y + 0.045f}, 0.0f, wood);
        }
        s.plates.push_back(p);
    }
    V lo = s.middle, hi = s.middle;
    auto include = [&](V p){ lo = glm::min(lo, p); hi = glm::max(hi, p); };
    for (const Plate& p : s.plates) include(p.foot + V(0.0f, p.height, 0.0f));
    for (const Lantern& l : s.lanterns) include(l.foot);
    s.range = 0.5f * (lo + hi);
    s.reach = 0.5f * glm::distance(lo, hi) + 2.0f;
    s.sunlit = world.sunlit ? world.sunlit(s.middle) : 1.0f;
    fill(s);
    return stand;
}

void Targets::fill(Stand& s) const{
    std::mt19937 dice((unsigned)s.cell.first * 7919u ^ (unsigned)s.cell.second * 104729u ^ (unsigned)s.filled * 31337u);
    auto random = [&](float a, float b){ return a + (b - a) * (float)(dice() >> 8) / 16777216.0f; };
    const int count = FEWEST + (int)(dice() % (MOST - FEWEST + 1));
    s.things.clear();
    for (int i = 0; i < count; ++i){
        Thing t;
        t.kind = random(0.0f, 1.0f) < 0.62f ? BOTTLE : CAN;
        t.shape = t.kind == BOTTLE ? (int)(dice() % BOTTLES) : 0;
        t.tint = t.kind == BOTTLE ? GLASSES[dice() % 5] : LABELS[dice() % 5];
        const float x = glm::mix(-HALF + 0.20f, HALF - 0.20f, count > 1 ? (float)i / (count - 1) : 0.5f) + random(-0.09f, 0.09f), z = random(-0.03f, 0.03f);
        t.position = s.middle + V(s.along.x * x + s.out.x * z, 0.5f * heightOf(t), s.along.y * x + s.out.y * z);
        t.turn = glm::angleAxis(random(0.0f, 6.28f), Y_AXIS);
        s.things.push_back(t);
    }
    ++s.filled;
    s.empty = 0.0f;
}

void Targets::findObstacles(vec2 p, float within, std::vector<Boat::Obstacle>& obstacles) const{
    if (!enabled) return;
    for (const auto& s : stands){
        const vec2 m(s->middle.x, s->middle.z);
        if (glm::distance(m, p) < within + HALF) obstacles.push_back({m - s->along * HALF, m + s->along * HALF, 0.12f});
        if (glm::distance(vec2(s->range.x, s->range.z), p) > within + s->reach) continue;
        auto post = [&](vec2 at, float radius){ if (glm::distance(at, p) < within) obstacles.push_back({at, at, radius}); };
        for (const Lantern& l : s->lanterns) post({l.foot.x, l.foot.z}, 0.08f);
        for (const Plate& q : s->plates){
            const vec2 foot(q.foot.x, q.foot.z);
            if (!q.hangs && q.stands()) post(foot, 0.10f);
            if (q.hangs) for (float side : {-0.62f, 0.62f}) post(foot + s->along * side, 0.08f);
        }
    }
}

// ------------------------------------------------------------------------- moving

void Targets::update(float dt, glm::vec3 camera, glm::vec3 view){
    if (!enabled){ stands.clear(); shards.clear(); return; }
    quiet = std::max(quiet - dt, 0.0f);
    const vec2 here(camera.x, camera.z);
    auto far = [&](const Stand& s){ return glm::distance(vec2(s.middle.x, s.middle.z), here); };
    stands.erase(std::remove_if(stands.begin(), stands.end(), [&](const auto& s){ return far(*s) > GONE; }), stands.end());
    const glm::ivec2 lo(glm::floor((here - NEAR) / Village::CELL)), hi(glm::floor((here + NEAR) / Village::CELL));
    for (int y = lo.y; y <= hi.y; ++y) for (int x = lo.x; x <= hi.x; ++x){
        const std::pair<int, int> cell(x, y);
        if (std::any_of(stands.begin(), stands.end(), [&](const auto& s){ return s->cell == cell; })) continue;
        const Village* v = world.village({x, y});
        if (!v || !v->stand.exists || glm::distance(v->stand.position, here) > NEAR) continue;
        stands.push_back(build(cell, v->stand));
        isNew = true;
    }

    dt = std::min(dt, 0.1f);
    if (dt <= 0.0f) return;
    const int steps = std::max((int)std::ceil(dt * 120.0f), 1);
    // nobody sees how new ones get there
    auto isUnseen = [&](V p){
        const V to = p - camera;
        const float distance = glm::length(to);
        return distance > 70.0f || glm::dot(to / std::max(distance, 1e-3f), view) < 0.25f;
    };
    for (auto& s : stands){
        runClock(*s, dt);
        for (Plate& p : s->plates) for (int i = 0; i < steps; ++i) move(*s, p, dt / steps);
        for (Lantern& l : s->lanterns){
            for (int i = 0; i < steps; ++i) move(l, dt / steps);
            if (!l.isLit() && (l.dark += dt) > RELIT && isUnseen(l.foot)) l.dark = -1.0f;
        }
        bool left = false;
        for (Thing& t : s->things){
            if (t.state == Thing::MOVES) for (int i = 0; i < steps && t.state == Thing::MOVES; ++i) move(*s, t, dt / steps);
            left = left || t.state == Thing::STANDS;
        }
        if (left) continue;
        s->empty += dt;
        if (s->empty > REFILL && isUnseen(s->middle)) fill(*s);
    }
    // the light on one of them after the other
    if (world.sunlit && !stands.empty() && ++tick % 6 == 0){
        Stand& s = *stands[tick / 6 % stands.size()];
        s.sunlit = world.sunlit(s.middle);
    }
    for (Shard& s : shards) for (int i = 0; i < steps && !s.lies; ++i) move(s, dt / steps);
    for (Shard& s : shards) s.life -= dt;
    shards.erase(std::remove_if(shards.begin(), shards.end(), [](const Shard& s){ return s.life <= 0.0f; }), shards.end());
}

float Targets::floorAt(glm::vec3 p) const{
    float floor = world.ground({p.x, p.z});
    for (const auto& s : stands){
        const vec2 to = vec2(p.x, p.z) - vec2(s->middle.x, s->middle.z);
        if (std::fabs(glm::dot(to, s->along)) < HALF && std::fabs(glm::dot(to, s->out)) < WIDE && p.y > s->middle.y - 0.03f) floor = std::max(floor, s->middle.y);
    }
    return floor;
}

// a can: it jumps, falls on its edge, and rolls until it lies on its side
void Targets::move(const Stand&, Thing& t, float dt){
    t.time += dt;
    t.velocity.y -= REngine::GRAVITY * dt;
    t.velocity *= 1.0f - 0.15f * dt;
    t.position += t.velocity * dt;
    turnBy(t.turn, t.spin, dt);

    const V axis = t.up();
    const float reach = 0.5f * CAN_HEIGHT * std::fabs(axis.y) + CAN_RADIUS * std::sqrt(std::max(1.0f - axis.y * axis.y, 0.0f));
    const float floor = floorAt(t.position);
    if (t.position.y - reach > floor + 0.002f) return;
    t.position.y = floor + reach;
    const float into = -t.velocity.y;
    if (into > 0.0f){
        if (into > 0.9f) sounds.push_back({Sound::CAN_FALLS, t.position, std::min(into / 5.0f, 1.0f)});
        t.velocity.y = into > 0.5f ? 0.36f * into : 0.0f;
        if (into > 0.5f) t.spin = t.spin * 0.55f + glm::cross(Y_AXIS, V(t.velocity.x, 0.0f, t.velocity.z)) * 9.0f + V(random(-1, 1), random(-1, 1), random(-1, 1)) * into * 1.2f;
    }
    if (into > 0.5f) return;
    // on the ground: it tips over, then it only rolls around its axis
    const V flat = glm::normalize(V(axis.x, 0.0f, axis.z) + V(1e-4f, 0.0f, 0.0f)), side = glm::cross(Y_AXIS, flat);
    const V rolling = side * glm::dot(t.velocity, side), sliding = V(t.velocity.x, 0.0f, t.velocity.z) - rolling;
    t.velocity -= sliding * approach(9.0f, dt) + rolling * approach(0.9f, dt);
    const V tip = glm::cross(axis, flat * (glm::dot(axis, flat) >= 0.0f ? 1.0f : -1.0f));
    const V roll = flat * glm::dot(glm::cross(Y_AXIS, t.velocity), flat) / CAN_RADIUS;
    t.spin += (tip * 9.0f + roll * std::max(1.0f - 2.0f * std::fabs(axis.y), 0.0f) - t.spin) * approach(16.0f, dt);
    if (glm::length(t.velocity) < 0.06f && std::fabs(axis.y) < 0.03f){ t.state = Thing::LIES; t.velocity = t.spin = V(0.0f); }
}

void Targets::move(Shard& s, float dt){
    s.velocity.y -= REngine::GRAVITY * dt;
    s.velocity *= 1.0f - 0.8f * dt;
    s.position += s.velocity * dt;
    turnBy(s.turn, s.spin, dt);
    const float floor = floorAt(s.position) + 0.006f;
    if (s.position.y > floor) return;
    s.position.y = floor;
    if (!s.heard && s.velocity.y < -1.5f){
        s.heard = true;
        // one sound for many of them
        if (quiet <= 0.0f){
            sounds.push_back({Sound::SHARDS, s.position, random(0.7f, 1.0f)});
            quiet = 0.45f;
        }
    }
    if (s.velocity.y > -0.7f){ s.lies = true; return; }
    s.velocity = V(s.velocity.x * 0.45f, -0.25f * s.velocity.y, s.velocity.z * 0.45f);
    s.spin *= 0.5f;
}

// ------------------------------------------------------------------------- the plates

void Targets::runClock(Stand& s, float dt){
    if (s.plates.empty()) return;
    auto standUp = [&]{
        for (Plate& p : s.plates) p.hit = false;
        s.clock = s.rest = -1.0f;
    };
    if (s.rest >= 0.0f){
        if ((s.rest += dt) > REST) standUp();
        return;
    }
    if (s.clock < 0.0f) return;
    s.clock += dt;
    if (std::all_of(s.plates.begin(), s.plates.end(), [](const Plate& p){ return p.hit; })){
        s.rest = 0.0f;
        sounds.push_back({Sound::WON, s.range, 1.0f});
    }
    else if (s.clock > LIMIT){
        sounds.push_back({Sound::LOST, s.range, 1.0f});
        standUp();
    }
}

void Targets::move(Stand&, Plate& p, float dt){
    if (p.hangs){
        // a pendulum, and with one rope it turns until its middle is below the other one
        p.speed += (-REngine::GRAVITY / (BEAM - p.height) * std::sin(p.angle) - 0.55f * p.speed) * dt;
        p.angle += p.speed * dt;
        const float hangs = p.hit ? std::atan(ROPE / std::sqrt(PLATE * PLATE - ROPE * ROPE)) : 0.0f;
        p.rolling += (55.0f * (hangs - p.roll) - 2.0f * p.rolling) * dt;
        p.roll += p.rolling * dt;
        return;
    }
    if (!p.hit){ // a spring pulls it up again
        if (p.angle == 0.0f) return;
        p.speed += (-46.0f * p.angle - 9.0f * p.speed) * dt;
        p.angle += p.speed * dt;
        if (std::fabs(p.angle) < 1e-3f && std::fabs(p.speed) < 1e-2f){ p.angle = p.speed = 0.0f; isNew = true; }
        return;
    }
    if (p.angle >= p.lies && p.speed == 0.0f) return;
    p.speed += 1.2f * REngine::GRAVITY / p.height * std::sin(p.angle) * dt;
    p.angle += p.speed * dt;
    if (p.angle < p.lies) return;
    p.angle = p.lies;
    if (p.speed > 1.5f) sounds.push_back({Sound::FALLS, p.foot, glm::clamp(p.speed / 5.0f, 0.3f, 1.0f)});
    p.speed = p.speed > 0.8f ? -0.22f * p.speed : 0.0f;
    isNew = true;
}

void Targets::move(Lantern& l, float dt){
    if (l.rock == 0.0f && l.rocking == 0.0f) return;
    l.rocking += (-190.0f * l.rock - 5.0f * l.rocking) * dt;
    l.rock += l.rocking * dt;
    if (std::fabs(l.rock) < 1e-3f && std::fabs(l.rocking) < 1e-2f) l.rock = l.rocking = 0.0f;
}

glm::mat4 Targets::matrixOf(const Stand& s, const Plate& p){
    const glm::mat4 I(1.0f);
    const V right(1.0f, 0.0f, 0.0f), ahead(0.0f, 0.0f, 1.0f);
    if (!p.hangs) return glm::translate(glm::rotate(basisOf(s, p.foot), p.angle, right), V(0.0f, p.height, 0.0f));
    // the rope on the left stays, and the plate turns around its end
    const V knot(-ROPE, std::sqrt(PLATE * PLATE - ROPE * ROPE), 0.0f);
    const glm::mat4 beam = glm::rotate(basisOf(s, p.foot + V(0.0f, BEAM, 0.0f)), -p.angle, right);
    return beam * glm::translate(I, V(0.0f, p.height - BEAM, 0.0f) + knot) * glm::rotate(I, -p.roll, ahead) * glm::translate(I, -knot);
}

int Targets::findLights(glm::vec3 camera, glm::vec4* lights, int most) const{
    std::vector<std::pair<float, V>> found;
    if (enabled) for (const auto& s : stands) for (const Lantern& l : s->lanterns){
        const float distance = glm::distance(l.foot, camera);
        if (l.isLit() && distance < LAMPS_DISTANCE) found.push_back({distance, l.flame()});
    }
    const int count = std::min((int)found.size(), most);
    std::partial_sort(found.begin(), found.begin() + count, found.end(), [](const auto& a, const auto& b){ return a.first < b.first; });
    for (int i = 0; i < count; ++i) lights[i] = glm::vec4(found[i].second, glm::smoothstep(LAMPS_DISTANCE, 0.6f * LAMPS_DISTANCE, found[i].first));
    return count;
}

// ------------------------------------------------------------------------- shooting

Targets::Hit Targets::trace(glm::vec3 from, glm::vec3 way, float furthest) const{
    Hit hit;
    hit.distance = furthest;
    if (!enabled) return hit;
    for (size_t i = 0; i < stands.size(); ++i){
        const Stand& s = *stands[i];
        for (size_t k = 0; k < s.things.size(); ++k){
            const Thing& t = s.things[k];
            if (t.state == Thing::GONE) continue;
            // the closest points of the way and of the axis of the thing
            const float r = radiusOf(t) + 0.008f, half = std::max(0.5f * heightOf(t) - 0.5f * r, 0.0f);
            const V axis = t.up(), to = t.position - from;
            const float b = glm::dot(way, axis), d = glm::dot(way, to), e = glm::dot(axis, to), n = std::max(1.0f - b * b, 1e-4f);
            const float up = glm::clamp((b * d - e) / n, -half, half), along = d + b * up;
            const float apart = glm::length(to + axis * up - way * along);
            if (along <= 0.0f || apart > r) continue;
            const float distance = along - std::sqrt(r * r - apart * apart);
            if (distance < hit.distance) hit = {Hit::THING, std::max(distance, 0.0f), (int)i, (int)k};
        }
        // the fence
        const V x(s.along.x, 0.0f, s.along.y), z(s.out.x, 0.0f, s.out.y), p = from - s.middle;
        const V start(glm::dot(p, x), p.y, glm::dot(p, z)), dir(glm::dot(way, x), way.y, glm::dot(way, z));
        for (const Stand::Box& box : s.boxes){
            const float in = enter(start, dir, box.lo, box.hi, hit.distance);
            if (in >= 0.0f && in < hit.distance) hit = {Hit::BOARD, in, (int)i, 0};
        }
        for (size_t k = 0; k < s.plates.size(); ++k){
            const Plate& q = s.plates[k];
            if (!q.stands()) continue;
            const glm::mat4 in = glm::inverse(matrixOf(s, q));
            const V a(in * glm::vec4(from, 1.0f)), d(in * glm::vec4(way, 0.0f));
            const float t = std::fabs(d.z) > 1e-5f ? -a.z / d.z : -1.0f;
            if (t > 0.0f && t < hit.distance && glm::length(vec2(a + d * t)) < PLATE + 0.01f) hit = {Hit::PLATE, t, (int)i, (int)k};
            if (q.hangs) continue;
            const float post = enter(a, d, {-0.035f, -q.height, 0.0f}, {0.035f, 0.0f, 0.06f}, hit.distance);
            if (post >= 0.0f && post < hit.distance) hit = {Hit::BOARD, post, (int)i, 0};
        }
        for (size_t k = 0; k < s.lanterns.size(); ++k){
            const V foot = s.lanterns[k].foot;
            const float t = enter(from, way, foot + V(-0.085f, 0.0f, -0.085f), foot + V(0.085f, 0.345f, 0.085f), hit.distance);
            if (t >= 0.0f && t < hit.distance) hit = {Hit::LANTERN, t, (int)i, (int)k};
        }
    }
    return hit;
}

void Targets::shoot(const Hit& hit, glm::vec3 at, glm::vec3 way){
    if (hit.stand < 0 || hit.stand >= (int)stands.size() || hit.thing < 0) return;
    Stand& s = *stands[hit.stand];
    if (hit.what == Hit::PLATE && hit.thing < (int)s.plates.size()){
        Plate& p = s.plates[hit.thing];
        if (!p.stands()) return;
        p.hit = true;
        // the frame and the plates can be shot at from behind too. Then they swing to the other side, but fall backwards
        const float into = glm::dot(way, V(s.out.x, 0.0f, s.out.y));
        p.speed = p.hangs ? 3.4f * into : 1.5f;
        if (!p.hangs) p.angle = std::max(p.angle, 0.02f);
        sounds.push_back({Sound::PLATE, at, 1.0f});
        if (s.clock < 0.0f){
            s.clock = 0.0f;
            sounds.push_back({Sound::START, s.range, 1.0f});
        }
        isNew = true;
        return;
    }
    if (hit.what == Hit::LANTERN && hit.thing < (int)s.lanterns.size()){
        Lantern& l = s.lanterns[hit.thing];
        l.rocking += 2.6f;
        if (!l.isLit()){ sounds.push_back({Sound::CAN, l.foot, 0.7f}); return; }
        sounds.push_back({Sound::GLASS, l.flame(), 0.8f});
        // as many pieces as a small bottle
        Thing glass;
        glass.shape = 2;
        glass.tint = V(0.62f, 0.64f, 0.60f);
        glass.position = l.flame();
        shatter(glass, at, way);
        l.dark = 0.0f;
        return;
    }
    if (hit.what != Hit::THING || hit.thing >= (int)s.things.size()) return;
    Thing& t = s.things[hit.thing];
    if (t.state == Thing::GONE) return;
    if (t.kind == BOTTLE){
        sounds.push_back({Sound::GLASS, t.position, 1.0f});
        shatter(t, at, way);
        t.state = Thing::GONE;
        return;
    }
    sounds.push_back({Sound::CAN, t.position, 1.0f});
    // hit below its middle it flies higher, and it turns around the place where it was hit
    const V arm = at - t.position;
    t.velocity = t.velocity * 0.3f + way * random(3.2f, 5.2f) + Y_AXIS * (random(2.3f, 3.6f) - 14.0f * glm::clamp(arm.y, -0.06f, 0.06f)) + V(-way.z, 0.0f, way.x) * random(-0.9f, 0.9f);
    // one that lies on the ground is hit from above, and jumps up from it
    t.velocity.y = std::max(t.velocity.y, random(2.2f, 3.4f));
    t.spin = glm::cross(arm, way) * 420.0f + glm::cross(Y_AXIS, way) * random(9.0f, 20.0f) + V(random(-5, 5), random(-5, 5), random(-5, 5));
    t.state = Thing::MOVES;
    t.time = 0.0f;
}

void Targets::shatter(const Thing& t, glm::vec3 at, glm::vec3 way){
    createMeshes();
    const V bottom = t.position - t.up() * 0.5f * heightOf(t);
    auto throwIt = [&](int mesh, V position, glm::quat turn, float size){
        Shard s;
        s.mesh = mesh;
        s.tint = t.tint;
        s.position = position;
        s.turn = turn;
        s.size = size;
        s.life = random(16.0f, 24.0f);
        // most of it goes with the bullet, and all of it away from where it was hit
        const V away = position - at, out = away / std::max(glm::length(away), 0.02f);
        const float close = std::exp(-glm::length(away) * 9.0f);
        s.velocity = way * random(0.4f, 4.6f) * (0.25f + close) + out * random(0.4f, 2.4f) + V(random(-0.6f, 0.6f), random(0.2f, 2.0f), random(-0.6f, 0.6f));
        s.spin = V(random(-1, 1), random(-1, 1), random(-1, 1)) * random(8.0f, 26.0f);
        shards.push_back(s);
    };
    for (int i = firstPiece[t.shape]; i < firstPiece[t.shape + 1]; ++i) throwIt(i, bottom + t.turn * pieces[i]->middle, t.turn, 1.0f);
    // and splinters
    const int all = (int)pieces.size();
    for (int i = 0; i < 22; ++i){
        const int mesh = std::uniform_int_distribution<int>(0, all - 1)(generator);
        throwIt(mesh, at + V(random(-0.03f, 0.03f), random(-0.05f, 0.05f), random(-0.03f, 0.03f)), glm::angleAxis(random(0.0f, 6.28f), glm::normalize(V(random(-1, 1), random(0.1f, 1), random(-1, 1)))), random(0.16f, 0.45f));
    }
    if ((int)shards.size() > MOST_SHARDS) shards.erase(shards.begin(), shards.end() - MOST_SHARDS);
}

bool Targets::hear(Sound& sound){
    if (sounds.empty()) return false;
    sound = sounds.back();
    sounds.pop_back();
    return true;
}

// ------------------------------------------------------------------------- drawing

// Bottles stand on y = 0, the middle of the can is at 0
void Targets::createMeshes(){
    if (!pieces.empty()) return;
    std::mt19937 dice(3);
    auto random = [&](float a, float b){ return a + (b - a) * (float)(dice() >> 8) / 16777216.0f; };
    for (int k = 0; k < BOTTLES; ++k){
        auto wall = [k](float u, float v, float in = 0.0f){
            const Ring o = outline(k, v);
            const float a = u * glm::two_pi<float>(), r = std::max(o.r - in, 0.001f);
            return V(-r * std::sin(a), o.y, r * std::cos(a));
        };
        bottles[k].surface(20, 36, [&](float u, float v){ return wall(u, v); }, [](float, float){ return V(1.0f); }, GLASS);
        for (int i = 0; i < 20; ++i) bottles[k].triangle({0.0f, 0.004f, 0.0f}, wall((i + 1) / 20.0f, 0.0f), wall(i / 20.0f, 0.0f), V(1.0f), GLASS);

        // the same, cut into plates with jagged edges
        firstPiece[k] = (int)pieces.size();
        const int ROWS = 5, COLUMNS[ROWS] = {4, 6, 6, 4, 2};
        const float cuts[ROWS + 1] = {0.0f, 0.14f, 0.27f, 0.42f, 0.66f, 1.0f};
        for (int row = 0; row < ROWS; ++row) for (int c = 0; c < COLUMNS[row]; ++c){
            const float u0 = (float)c / COLUMNS[row], u1 = (float)(c + 1) / COLUMNS[row], v0 = cuts[row], v1 = cuts[row + 1], du = 0.22f * (u1 - u0), dv = 0.30f * (v1 - v0);
            // around the edge: its corners and one more on each side
            glm::vec2 rim[8] = {{u0, v0}, {0.5f * (u0 + u1), v0}, {u1, v0}, {u1, 0.5f * (v0 + v1)}, {u1, v1}, {0.5f * (u0 + u1), v1}, {u0, v1}, {u0, 0.5f * (v0 + v1)}};
            for (glm::vec2& p : rim) p = {p.x + random(-du, du), row == 0 && p.y == v0 ? 0.0f : glm::clamp(p.y + random(-dv, dv), 0.0f, 1.0f)};
            const glm::vec2 m(0.5f * (u0 + u1), 0.5f * (v0 + v1));
            auto piece = std::make_unique<Piece>();
            piece->middle = V(0.0f);
            for (glm::vec2 p : rim) piece->middle += wall(p.x, p.y) / 8.0f;
            auto at = [&](glm::vec2 p, float in){ return wall(p.x, p.y, in) - piece->middle; };
            for (int i = 0; i < 8; ++i){
                const glm::vec2 a = rim[i], b = rim[(i + 1) % 8];
                piece->mesh.triangle(at(m, 0.0f), at(a, 0.0f), at(b, 0.0f), V(1.0f), GLASS);
                piece->mesh.triangle(at(m, WALL), at(b, WALL), at(a, WALL), V(1.0f), GLASS);
                piece->mesh.quad(at(a, 0.0f), at(a, WALL), at(b, WALL), at(b, 0.0f), V(1.6f), GLASS); // the edges shine
            }
            pieces.push_back(std::move(piece));
        }
        firstPiece[k + 1] = (int)pieces.size();
    }

    // --- a plate: boards that were cut round. Its front looks to -z
    const float thick = 0.022f;
    const int EDGES = 36;
    for (int i = 0; i < EDGES; ++i){
        auto at = [&](int n, float z){ const float a = glm::two_pi<float>() * n / EDGES; return V(PLATE * std::cos(a), PLATE * std::sin(a), z); };
        plate.triangle({0.0f, 0.0f, -thick}, at(i + 1, -thick), at(i, -thick), V(1.0f), PAINTED);
        plate.triangle({0.0f, 0.0f, thick}, at(i, thick), at(i + 1, thick), V(0.0f), PAINTED);
        plate.quad(at(i, -thick), at(i + 1, -thick), at(i + 1, thick), at(i, thick), V(0.0f), PAINTED);
    }
    // two slats hold the boards together
    for (float y : {-0.13f, 0.13f}) plate.box({-0.24f, y - 0.025f, thick}, {0.24f, y + 0.025f, thick + 0.018f}, V(0.19f, 0.145f, 0.10f), WOOD);
    post.box({-0.035f, -1.0f, thick}, {0.035f, 0.0f, thick + 0.05f}, V(0.17f, 0.13f, 0.09f), WOOD); // stretched to its height
    rope.tube({0.0f, 0.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, 0.008f, 0.008f, V(0.34f, 0.27f, 0.17f), HEMP, 6);

    // the can: a paper label between two rims. color: metal, or 0 where the label is
    const float h = 0.5f * CAN_HEIGHT, r = CAN_RADIUS;
    const Ring o[] = {{0.0f, -h + 0.004f}, {r - 0.004f, -h + 0.004f}, {r - 0.002f, -h}, {r, -h + 0.002f}, {r - 0.0015f, -h + 0.008f}, {r - 0.0012f, h - 0.008f}, {r, h - 0.002f}, {r - 0.002f, h}, {r - 0.004f, h - 0.004f}, {0.0f, h - 0.004f}};
    const int SIDES = 20;
    for (int i = 0; i + 1 < (int)(sizeof(o) / sizeof(o[0])); ++i) for (int k = 0; k < SIDES; ++k){
        auto at = [&](int j, int n){ const float a = glm::two_pi<float>() * n / SIDES; return V(-o[j].r * std::sin(a), o[j].y, o[j].r * std::cos(a)); };
        const V color = i == 4 ? V(0.0f) : V(0.50f, 0.50f, 0.49f);
        can.quad(at(i, k), at(i, k + 1), at(i + 1, k + 1), at(i + 1, k), color, TIN);
        if (i == 4) for (size_t n = can.getVertices().size() - 6; n < can.getVertices().size(); ++n){ // round
            ShapeMesh::Vertex& v = can.getVertices()[n];
            v.normal = glm::normalize(V(v.position.x, 0.0f, v.position.z));
        }
    }
}

void Targets::draw(Shader& shader, const glm::mat4& viewProj, glm::vec3 camera, bool reflected){
    if (stands.empty() && shards.empty()) return;
    if (!uploaded){
        createMeshes();
        for (ShapeMesh& m : bottles) m.upload();
        for (auto& p : pieces) p->mesh.upload();
        can.upload();
        if (!ShapeMesh::read("models/lantern/lantern.mesh", "PART", {&lamp[0], &lamp[1]})) std::cerr << "Couldn't load the lantern" << std::endl;
        for (ShapeMesh* m : {&plate, &post, &rope, &lamp[0], &lamp[1]}) m->upload();
        uploaded = true;
    }
    auto seen = [&](V p, float r){
        const glm::vec4 q = viewProj * glm::vec4(p, 1.0f);
        return q.w > -r && std::fabs(q.x) < q.w + 2.0f * r && std::fabs(q.y) < q.w + 2.0f * r;
    };
    for (auto& s : stands){
        const float distance = glm::distance(s->middle, camera);
        if (distance > (reflected ? 120.0f : NEAR) || !seen(s->range, s->reach)) continue;
        if (!s->mesh.isReady()) s->mesh.upload();
        shader.setFloat("sunlit", s->sunlit);
        shader.setVec3("tint", V(1.0f));
        shader.setMatrix("model", basisOf(*s, s->middle));
        s->mesh.draw();
        for (const Plate& p : s->plates) drawPlate(shader, *s, p, distance < THINGS_DISTANCE);
        for (const Lantern& l : s->lanterns){
            // it rocks on the edge of its bottom
            const glm::mat4 m = glm::rotate(glm::translate(glm::mat4(1.0f), l.foot + V(0.0f, 0.10f * std::fabs(l.rock), 0.0f)), l.rock, V(s->along.x, 0.0f, s->along.y)) * glm::rotate(glm::mat4(1.0f), l.turn, Y_AXIS);
            shader.setMatrix("model", m);
            lamp[0].draw();
            if (l.isLit()) lamp[1].draw();
        }
        if (distance > THINGS_DISTANCE || reflected) continue;
        for (const Thing& t : s->things){
            if (t.state == Thing::GONE) continue;
            shader.setVec3("tint", t.tint);
            shader.setMatrix("model", glm::translate(glm::mat4(1.0f), t.position) * glm::mat4_cast(t.turn) * glm::translate(glm::mat4(1.0f), V(0.0f, t.kind == BOTTLE ? -0.5f * heightOf(t) : 0.0f, 0.0f)));
            (t.kind == BOTTLE ? bottles[t.shape] : can).draw();
        }
    }
    if (reflected) return;
    for (const Shard& s : shards){
        if (glm::distance(s.position, camera) > 45.0f || !seen(s.position, 0.2f)) continue;
        shader.setVec3("tint", s.tint);
        shader.setMatrix("model", glm::scale(glm::translate(glm::mat4(1.0f), s.position) * glm::mat4_cast(s.turn), V(s.size * glm::smoothstep(0.0f, 1.5f, s.life))));
        pieces[s.mesh]->mesh.draw();
    }
}

void Targets::drawPlate(Shader& shader, const Stand& s, const Plate& p, bool close){
    const glm::mat4 m = matrixOf(s, p);
    shader.setMatrix("model", m);
    plate.draw();
    if (!p.hangs){
        shader.setMatrix("model", glm::scale(m, V(1.0f, p.height + 0.05f, 1.0f)));
        post.draw();
        return;
    }
    if (!close) return;
    // the ropes hang from the beam. The right one is torn when it was hit
    const float knot = std::sqrt(PLATE * PLATE - ROPE * ROPE), length = BEAM - p.height - knot;
    const glm::mat4 beam = glm::rotate(basisOf(s, p.foot + V(0.0f, BEAM, 0.0f)), -p.angle, V(1.0f, 0.0f, 0.0f));
    for (float side : {-1.0f, 1.0f}){
        shader.setMatrix("model", glm::scale(glm::translate(beam, V(side * ROPE, 0.0f, 0.0f)), V(1.0f, side > 0.0f && p.hit ? 0.45f * length : length + 0.02f, 1.0f)));
        rope.draw();
    }
}

void Targets::drawShadows(Shader& shader, const glm::mat4& viewProj){
    for (auto& s : stands){
        const glm::vec4 q = viewProj * glm::vec4(s->range, 1.0f);
        const float more = s->reach * glm::length(V(viewProj[0][0], viewProj[1][0], viewProj[2][0]));
        if (std::fabs(q.x) > 1.1f + more || std::fabs(q.y) > 1.1f + more) continue;
        if (!s->mesh.isReady()) s->mesh.upload();
        shader.setMatrix("model", basisOf(*s, s->middle));
        s->mesh.draw();
        if (uploaded) for (const Plate& p : s->plates) drawPlate(shader, *s, p, false);
    }
}
