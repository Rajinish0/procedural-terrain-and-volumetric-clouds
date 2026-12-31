#include "race.h"
#include "engine_consts.h"
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>

using glm::vec2;
using glm::vec3;

namespace {
    constexpr int MASK_UNIT = 11; // texture units, and the next one
    constexpr float FRONT_ROW = 11.0f, ROW = 5.6f; // m from the starting line, the gate has to be seen from there

    vec2 flat(vec3 v){ return {v.x, v.z}; }
    vec2 rightOf(vec2 along){ return {-along.y, along.x}; }

    float toBox(vec2 p, vec2 lo, vec2 hi){ return glm::length(glm::max(glm::max(lo - p, p - hi), 0.0f)); }
}

Race::Entry::~Entry(){ if (texture) glDeleteTextures(1, &texture); }

Race::Race(const std::string& directory, float waterHeight, World w) :directory(directory), waterHeight(waterHeight), world(std::move(w)){
    const vec3 paints[DRIVERS] = {{0.035f, 0.20f, 0.46f}, {0.10f, 0.33f, 0.07f}, {0.68f, 0.66f, 0.60f}};
    const glm::vec4 ponchos[DRIVERS] = {{0.040f, 0.075f, 0.15f, 2.0f}, {0.21f, 0.145f, 0.035f, 2.0f}, {0.050f, 0.050f, 0.053f, 2.0f}};
    const float skills[DRIVERS] = {0.97f, 0.90f, 0.935f};
    for (int i = 0; i < DRIVERS; ++i){
        Driver d{Buggy(waterHeight, world.ground)};
        d.paint = paints[i];
        d.poncho = ponchos[i];
        d.skill = skills[i];
        d.reaction = 0.12f + 0.11f * i;
        drivers.push_back(d);
    }
}

Race::~Race() = default;

// ------------------------------------------------------------------------- the tracks

std::vector<float> Race::measureSpeeds(const Circuit& c){
    const int n = (int)c.points.size(), reach = 3;
    const float step = c.length / n;
    std::vector<float> speeds(n);
    for (int i = 0; i < n; ++i){
        const float curve = std::fabs(c.points[i].curve);
        float v = std::sqrt(0.66f * 9.81f / std::max(curve, 1e-3f));
        // over the top of a hill it would fly
        const float top = 2.0f * c.points[i].position.y - c.points[(i + reach) % n].position.y - c.points[(i + n - reach) % n].position.y;
        const float bent = top / (reach * step * reach * step);
        if (bent > 1e-3f) v = std::min(v, std::sqrt(1.1f * 9.81f / bent));
        speeds[i] = glm::clamp(v, 6.5f, 1.05f * Buggy::MAX_SPEED);
    }
    for (int i = 2 * n; i > 0; --i){ // he has to brake in time
        const float next = speeds[i % n];
        speeds[(i - 1) % n] = std::min(speeds[(i - 1) % n], std::sqrt(next * next + 2.0f * 4.6f * step));
    }
    return speeds;
}

std::vector<glm::u16> Race::paintMask(const Circuit& c, vec2& corner, float& size){
    const vec2 room = c.hi - c.lo;
    size = std::max(room.x, room.y) + 2.0f * SPREAD + 4.0f;
    corner = 0.5f * (c.lo + c.hi) - 0.5f * size;
    const float texel = size / MASK;
    std::vector<float> distance(MASK * MASK, SPREAD);
    const int n = (int)c.points.size();
    for (int i = 0; i < n; ++i){
        const vec2 a = flat(c.points[i].position), b = flat(c.points[(i + 1) % n].position), way = b - a;
        const glm::ivec2 lo = glm::max(glm::ivec2(glm::floor((glm::min(a, b) - SPREAD - corner) / texel)), 0),
                         hi = glm::min(glm::ivec2(glm::ceil((glm::max(a, b) + SPREAD - corner) / texel)), MASK - 1);
        for (int y = lo.y; y <= hi.y; ++y) for (int x = lo.x; x <= hi.x; ++x){
            const vec2 p = corner + (vec2(x, y) + 0.5f) * texel - a;
            const float d = glm::distance(p, way * glm::clamp(glm::dot(p, way) / glm::dot(way, way), 0.0f, 1.0f));
            distance[y * MASK + x] = std::min(distance[y * MASK + x], d);
        }
    }
    std::vector<glm::u16> mask(MASK * MASK);
    for (size_t i = 0; i < mask.size(); ++i) mask[i] = (glm::u16)(distance[i] / SPREAD * 65535.0f + 0.5f);
    return mask;
}

std::unique_ptr<Race::Entry> Race::build(glm::ivec2 region, float water){
    auto e = std::make_unique<Entry>();
    e->circuit = Circuit::get(region, water);
    if (!e->circuit->exists()) return e;
    e->speeds = measureSpeeds(*e->circuit);
    e->mask = paintMask(*e->circuit, e->corner, e->size);
    RaceModels::buildProps(e->props, *e->circuit);
    return e;
}

void Race::loadAround(vec2 p){
    if (pending.valid() && pending.wait_for(std::chrono::seconds(0)) == std::future_status::ready){
        entries[pendingRegion] = pending.get();
        isNew = true;
    }
    auto boxOf = [](glm::ivec2 region){ return vec2(Circuit::firstCell(region)) * Village::CELL; };
    for (auto it = entries.begin(); it != entries.end();){
        const vec2 lo = boxOf({it->first.first, it->first.second});
        if (toBox(p, lo, lo + Circuit::REGION) < 800.0f){ ++it; continue; }
        if (nearest == it->second.get()) nearest = nullptr;
        it = entries.erase(it);
    }
    if (!pending.valid()){
        const glm::ivec2 here = Circuit::regionOf(p);
        float closest = REACH;
        for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x){
            const glm::ivec2 r = here + glm::ivec2(x, y);
            const vec2 lo = boxOf(r);
            const float d = toBox(p, lo, lo + Circuit::REGION);
            if (d >= closest || entries.count({r.x, r.y})) continue;
            closest = d;
            pendingRegion = {r.x, r.y};
        }
        if (closest < REACH) pending = std::async(std::launch::async, build, glm::ivec2(pendingRegion.first, pendingRegion.second), waterHeight);
    }

    // the drivers stay where they are while there is a race
    if (nearest && (state == COUNTING || state == RACING)) return;
    Entry* best = nullptr;
    float closest = 1e9f;
    for (auto& [region, e] : entries){
        if (!e->circuit->exists()) continue;
        const float d = toBox(p, e->circuit->lo, e->circuit->hi) + (e.get() == nearest ? 0.0f : 40.0f);
        if (d < closest){ closest = d; best = e.get(); }
    }
    if (best == nearest) return;
    nearest = best;
    line();
}

float Race::gripAt(vec2 p) const{ return isOnTrack(p) ? 1.0f : 0.86f; }

bool Race::isOnTrack(vec2 p) const{
    return enabled && nearest && nearest->circuit->distanceTo(p, Circuit::HALF) < Circuit::HALF;
}

bool Race::isNear(vec2 p, float margin) const{
    if (!enabled) return false;
    const float reach = Circuit::HALF + margin;
    for (const auto& [region, e] : entries)
        if (e->circuit->exists() && toBox(p, e->circuit->lo, e->circuit->hi) < reach && e->circuit->distanceTo(p, reach) < reach) return true;
    return false;
}

vec2 Race::placeOf(int i, float* heading) const{
    const Circuit::Point p = nearest->circuit->at(-(FRONT_ROW + ROW * (i / 2)));
    if (heading) *heading = std::atan2(p.along.x, -p.along.y);
    return flat(p.position) + rightOf(p.along) * (i % 2 ? 1.95f : -1.95f);
}

bool Race::findStart(vec2 from, float within, vec2& position, float& heading) const{
    if (!enabled || !nearest) return false;
    position = placeOf(DRIVERS, &heading);
    return glm::distance(from, position) < within;
}

// ------------------------------------------------------------------------- the race

void Race::line(){
    state = WAITING;
    time = ready = playerFinished = 0.0f;
    lamps = 0;
    joined = false;
    if (!nearest) return;
    for (int i = 0; i < DRIVERS; ++i){
        Driver& d = drivers[i];
        float heading;
        const vec2 p = placeOf(i, &heading);
        d.car.place(p, glm::degrees(heading));
        d.finished = d.stuck = 0.0f;
        d.wanted = d.aside = i % 2 ? 1.95f : -1.95f;
        d.along = nearest->circuit->length - (FRONT_ROW + ROW * (i / 2));
        d.way = d.along - nearest->circuit->length;
    }
}

// Counts the way around the track. False when somebody has left out too much of it, then it doesn't count
bool Race::follow(const Circuit& c, vec2 p, float& way, float& along, float& aside){
    float now, side;
    if (c.distanceTo(p, LOST, &now, &side) > LOST) return false;
    const float moved = std::remainder(now - along, c.length);
    if (std::fabs(moved) > SHORTCUT) return false;
    way += moved;
    along = now;
    aside = side;
    return true;
}

bool Race::isWaiting(const Driver& d, int i) const{ return glm::distance(flat(d.car.getPos()), placeOf(i)) < 1.6f && std::fabs(d.car.getSpeed()) < 0.4f; }

void Race::begin(){
    state = COUNTING;
    time = 0.0f;
    lamps = 0;
    playerWay = -(FRONT_ROW + ROW * (DRIVERS / 2));
    playerAlong = nearest->circuit->length + playerWay;
    playerFinished = 0.0f;
    joined = true;
    for (int i = 0; i < DRIVERS; ++i){
        drivers[i].finished = drivers[i].stuck = 0.0f;
        drivers[i].way = -(FRONT_ROW + ROW * (i / 2));
        drivers[i].along = nearest->circuit->length + drivers[i].way;
    }
}

void Race::update(float dt, vec3 cameraNow, Buggy* now, float grip){
    camera = cameraNow;
    player = now;
    if (!enabled){ nearest = nullptr; state = WAITING; return; }
    loadAround(flat(camera));
    if (!nearest){ state = WAITING; return; } // he is so far away that the track isn't there any more
    if (dt <= 0.0f) return;
    dt = std::min(dt, 0.25f);
    const Circuit& c = *nearest->circuit;
    const vec3 gate = c.points[0].position + Y_AXIS * 4.0f;
    const bool close = toBox(flat(camera), c.lo, c.hi) < CAR_DISTANCE;

    bool away = true; // is he somewhere else?
    if (player) away = c.distanceTo(flat(player->getPos()), LOST) > LOST;
    if (state == COUNTING || state == RACING){
        if (away) state = OVER; // the others go on without him
    }
    if (!close && state != RACING && state != COUNTING){
        if (state == OVER) line();
        return;
    }

    if (state == WAITING){
        const bool stands = player && glm::distance(flat(player->getPos()), placeOf(DRIVERS)) < 2.4f && glm::length(player->getVelocity()) < 0.5f
                         && glm::dot(flat(player->getDirection()), c.at(-10.0f).along) > 0.7f;
        ready = stands ? ready + dt : 0.0f;
        if (ready > 0.9f) begin();
    }
    else if (state == COUNTING){
        time += dt;
        const int before = lamps;
        lamps = std::min((int)(time / (COUNTDOWN / 3.6f)), 3);
        if (lamps > before) sounds.push_back({Sound::LAMP, gate, 1.0f});
        if (player && playerAlong < c.length && follow(c, flat(player->getPos()), playerWay, playerAlong, playerAside) && playerWay > -FRONT_ROW){ line(); return; } // too early
        if (time >= COUNTDOWN){
            state = RACING;
            time = 0.0f;
            sounds.push_back({Sound::GO, gate, 1.0f});
        }
    }
    else time += dt;

    if (state == RACING && player && playerFinished == 0.0f){
        const float before = playerWay;
        follow(c, flat(player->getPos()), playerWay, playerAlong, playerAside);
        const int lap = (int)std::floor(playerWay / c.length);
        if (before >= 0.0f && lap > (int)std::floor(before / c.length)) sounds.push_back({lap >= LAPS ? Sound::FINISH : Sound::LAP, gate, 1.0f});
        if (playerWay >= LAPS * c.length) playerFinished = time;
    }

    for (Driver& d : drivers) drive(d, dt, grip);

    // --- they push each other
    for (int i = 0; i < DRIVERS; ++i){
        for (int k = i + 1; k < DRIVERS; ++k) bump(drivers[i].car, drivers[k].car);
        if (player) bump(drivers[i].car, *player);
        const float crash = drivers[i].car.takeCrash(), bang = drivers[i].car.takeBang();
        if (crash > 2.5f) sounds.push_back({Sound::TREE, drivers[i].car.getPos(), std::min(crash / 9.0f, 1.0f)});
        if (bang > 0.0f) sounds.push_back({Sound::BANG, drivers[i].car.getExhaust(), bang});
    }
    if (sounds.size() > 16) sounds.erase(sounds.begin(), sounds.end() - 16);

    const bool all = std::all_of(drivers.begin(), drivers.end(), [](const Driver& d){ return d.finished > 0.0f; });
    if (state == RACING && playerFinished > 0.0f && (all || time > playerFinished + 6.0f)) state = OVER;
    if (state == OVER){
        bool home = true;
        for (int i = 0; i < DRIVERS; ++i) home = home && isWaiting(drivers[i], i);
        if (home) line();
    }
}

void Race::drive(Driver& d, float dt, float grip){
    const Circuit& c = *nearest->circuit;
    const int i = (int)(&d - drivers.data()), n = (int)c.points.size();
    Buggy& car = d.car;
    const vec2 p = flat(car.getPos());
    const float speed = car.getSpeed();
    if (!follow(c, p, d.way, d.along, d.aside)) d.stuck += dt;
    if (state == RACING && d.finished == 0.0f && d.way >= LAPS * c.length) d.finished = time;

    const bool racing = state == RACING && d.finished == 0.0f, homewards = state == OVER || d.finished > 0.0f;
    if ((state == RACING && time < d.reaction) || !(racing || homewards)){ // he waits, with his foot on the pedal
        car.obstacles.clear();
        car.update(dt);
        return;
    }

    // --- how fast
    const float slow = std::sqrt(std::max(grip, 0.2f)) * (grip < 0.9f ? 0.91f : 1.0f); // careful when it is slippery
    float wanted = nearest->speeds[(int)(d.along / c.length * n) % n] * slow * d.skill;
    car.power = 0.90f + 0.10f * d.skill;
    if (racing && player && playerFinished == 0.0f){ // nobody drives alone
        const float ahead = d.way - playerWay;
        const float help = glm::smoothstep(15.0f, 90.0f, -ahead) * 0.09f - glm::smoothstep(20.0f, 110.0f, ahead) * 0.17f;
        wanted *= 1.0f + help;
        car.power *= 1.0f + 1.6f * help;
    }
    float left = 1e9f; // m to his place
    if (homewards){
        wanted = std::min(wanted, 11.0f);
        left = std::remainder(c.length - (FRONT_ROW + ROW * (i / 2)) - d.along, c.length);
        if (left < -8.0f) left += c.length;
        wanted = std::min(wanted, left > 0.3f ? 0.8f + std::sqrt(2.0f * 2.5f * left) : 0.0f);
    }

    std::vector<Boat::Obstacle> living;
    if (world.living) world.living(car.getPos(), 5.0f + speed, living);

    // --- where on the track: inside in the curves, beside the others
    float curve = 0.0f;
    for (float ahead : {4.0f, 10.0f, 18.0f}) curve += c.at(d.along + ahead).curve / 3.0f;
    float line = glm::clamp(curve * 55.0f, -1.0f, 1.0f) * (Circuit::HALF - 1.7f);
    if (homewards && left < 45.0f) line = i % 2 ? 1.95f : -1.95f;
    else {
        line = 0.65f * line + (i - 1) * 0.7f;
        auto dodge = [&](vec2 at, float itsSpeed){
            const vec2 off = at - p, nose = flat(car.getDirection());
            const float ahead = glm::dot(off, nose), side = glm::dot(off, rightOf(nose));
            if (ahead < 0.5f || ahead > 5.0f + 0.7f * std::max(speed - itsSpeed, 0.0f) + 0.25f * speed || std::fabs(side) > 2.5f) return;
            // where there is more room
            const float place = d.aside + side;
            line = place > 0.0f ? place - 2.6f : place + 2.6f;
            if (ahead < 4.5f && std::fabs(side) < 1.5f) wanted = std::min(wanted, std::max(itsSpeed - 0.5f, 2.5f));
        };
        for (const Driver& o : drivers) if (&o != &d) dodge(flat(o.car.getPos()), o.car.getSpeed());
        if (player) dodge(flat(player->getPos()), player->getSpeed());
        for (const Boat::Obstacle& o : living) dodge(0.5f * (o.a + o.b), 0.0f);
    }
    line = glm::clamp(line, -Circuit::HALF + 1.2f, Circuit::HALF - 1.2f);
    d.wanted += glm::clamp(line - d.wanted, -3.2f * dt, 3.2f * dt);

    // --- the steering wheel: towards a point ahead of him
    const float look = homewards && left < 12.0f ? glm::clamp(left, 2.5f, 6.0f) : 4.0f + 0.50f * std::max(speed, 0.0f);
    const Circuit::Point q = c.at(d.along + look);
    const vec2 to = flat(q.position) + rightOf(q.along) * d.wanted - p;
    const float off = std::remainder(std::atan2(to.x, -to.y) - car.getHeading(), glm::two_pi<float>());
    const float angle = std::atan(2.0f * Buggy::BASE * std::sin(glm::clamp(off, -1.5f, 1.5f)) / std::max(glm::length(to), 2.0f));
    const float widest = std::min(0.55f, 0.055f + 1.35f * Buggy::BASE * 9.81f * car.grip / std::max(speed * speed, 1.0f));
    float gas = glm::clamp((wanted - speed) * 0.9f, -1.0f, 1.0f);
    if (grip < 0.9f){ // on snow the wheels must not lock or spin, and in a curve they need the grip to steer
        const float used = std::min(speed * speed * std::sin(std::min(std::fabs(off), 1.5f)) * 2.0f / std::max(glm::length(to), 2.0f) / (grip * 9.81f), 0.95f);
        const float rest = std::sqrt(1.0f - used * used) * grip;
        gas = glm::clamp(gas, -0.80f * rest, 1.15f * rest);
    }
    if (std::fabs(off) > 1.9f && speed < 4.0f) gas = 0.6f; // he turns around
    if (gas < 0.0f && gas > -0.25f) gas = 0.0f;
    if (homewards && left < 0.4f) gas = speed > 0.3f ? -0.6f : 0.0f;
    car.steer(gas, glm::clamp(angle / widest * 1.15f, -1.0f, 1.0f));

    car.grip = grip * (std::fabs(d.aside) < Circuit::HALF ? 1.0f : 0.86f);
    car.obstacles = std::move(living);
    for (const Boat::Obstacle& o : nearest->props.obstacles) if (glm::distance(o.a, p) < 6.0f) car.obstacles.push_back(o);
    if (std::fabs(d.aside) > Circuit::HALF && world.obstacles) world.obstacles(car.getPos(), 5.0f, car.obstacles);
    car.update(dt);

    // --- he starts again on the track when he can't go on
    const bool stands = homewards && left < 1.0f;
    d.stuck = (speed < 1.2f && !stands) || std::fabs(d.aside) > 22.0f ? d.stuck + dt : std::max(d.stuck - 2.0f * dt, 0.0f);
    if (d.stuck > 3.0f){
        const Circuit::Point back = c.at(d.along);
        car.place(flat(back.position) + rightOf(back.along) * glm::clamp(d.aside, -2.0f, 2.0f), glm::degrees(std::atan2(back.along.x, -back.along.y)));
        d.stuck = 0.0f;
    }
}

void Race::bump(Buggy& a, Buggy& b){
    if (!a.isPlaced() || !b.isPlaced() || glm::distance(a.getPos(), b.getPos()) > 3.8f) return;
    const vec2 noseA = flat(a.getDirection()), noseB = flat(b.getDirection());
    float deepest = 0.0f;
    vec2 normal(0.0f), atA(0.0f), atB(0.0f);
    for (float x : {-0.95f, 0.0f, 0.95f}) for (float y : {-0.95f, 0.0f, 0.95f}){
        const vec2 off = flat(a.getPos()) + noseA * x - flat(b.getPos()) - noseB * y;
        const float distance = glm::length(off), deep = 1.90f - distance;
        if (deep <= deepest || distance < 1e-3f) continue;
        deepest = deep;
        normal = off / distance;
        atA = noseA * x;
        atB = noseB * y;
    }
    if (deepest <= 0.0f) return;
    const float into = glm::dot(flat(a.getVelocity() - b.getVelocity()), normal);
    const vec2 impulse = into < 0.0f ? -normal * into * 0.62f : vec2(0.0f);
    a.shove(normal * deepest * 0.35f, impulse, atA);
    b.shove(-normal * deepest * 0.35f, -impulse, atB);
    if (-into > 1.8f) sounds.push_back({Sound::CRASH, 0.5f * (a.getPos() + b.getPos()), std::min(-into / 9.0f, 1.0f)});
}

int Race::getPlace() const{
    int place = 1;
    for (const Driver& d : drivers)
        place += playerFinished > 0.0f ? d.finished > 0.0f && d.finished < playerFinished : d.finished > 0.0f || d.way > playerWay;
    return place;
}

int Race::getLap() const{ return nearest ? glm::clamp((int)std::floor(playerWay / nearest->circuit->length) + 1, 1, LAPS) : 1; }

bool Race::findWayBack(vec2& p) const{
    if (state != RACING || !player || playerFinished > 0.0f || !nearest) return false;
    const Circuit& c = *nearest->circuit;
    float along;
    const float d = c.distanceTo(flat(player->getPos()), LOST, &along);
    if (d < 14.0f && std::fabs(std::remainder(along - playerAlong, c.length)) < SHORTCUT) return false;
    p = flat(c.at(playerAlong + 10.0f).position);
    return true;
}

bool Race::hear(Sound& sound){
    if (sounds.empty()) return false;
    sound = sounds.back();
    sounds.pop_back();
    return true;
}

void Race::findObstacles(vec2 p, float within, std::vector<Boat::Obstacle>& obstacles, bool cars) const{
    if (!enabled) return;
    for (const auto& [region, e] : entries){
        if (!e->circuit->exists() || toBox(p, e->circuit->lo, e->circuit->hi) > within + 10.0f) continue;
        for (const Boat::Obstacle& o : e->props.obstacles) if (glm::distance(0.5f * (o.a + o.b), p) < within + o.radius + 0.5f * glm::distance(o.a, o.b)) obstacles.push_back(o);
    }
    if (cars && nearest) for (const Driver& d : drivers){
        const vec2 at = flat(d.car.getPos()), nose = flat(d.car.getDirection()) * 0.85f;
        if (d.car.isPlaced() && glm::distance(at, p) < within + 2.0f) obstacles.push_back({at - nose, at + nose, 0.85f});
    }
}

// ------------------------------------------------------------------------- drawing

void Race::upload(Entry& e){
    glGenTextures(1, &e.texture);
    glActiveTexture(GL_TEXTURE0 + MASK_UNIT);
    glBindTexture(GL_TEXTURE_2D, e.texture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 2);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R16, MASK, MASK, 0, GL_RED, GL_UNSIGNED_SHORT, e.mask.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glActiveTexture(GL_TEXTURE0);
    e.mask.clear();
    e.mask.shrink_to_fit();
}

void Race::bind(Shader& shader, bool reflected) const{
    // the two closest ones
    const Entry* two[2] = {};
    float far[2] = {1e9f, 1e9f};
    if (enabled && !reflected) for (const auto& [region, e] : entries){
        if (!e->circuit->exists()) continue;
        if (!e->texture) const_cast<Race*>(this)->upload(*e);
        const float d = toBox(flat(camera), e->circuit->lo, e->circuit->hi);
        if (d < far[0]){ two[1] = two[0]; far[1] = far[0]; two[0] = e.get(); far[0] = d; }
        else if (d < far[1]){ two[1] = e.get(); far[1] = d; }
    }
    for (int i = 0; i < 2; ++i){
        const std::string k = "[" + std::to_string(i) + "]";
        shader.setInt("circuitMask" + k, MASK_UNIT + i);
        glm::vec4 area(0.0f), start(0.0f);
        if (two[i]){
            const Circuit::Point& p = two[i]->circuit->points[0];
            area = glm::vec4(two[i]->corner, two[i]->size, 1.0f);
            start = glm::vec4(p.position.x, p.position.z, p.along);
            glActiveTexture(GL_TEXTURE0 + MASK_UNIT + i);
            glBindTexture(GL_TEXTURE_2D, two[i]->texture);
        }
        shader.setVec4("circuitArea" + k, area);
        shader.setVec4("circuitStart" + k, start);
    }
    glActiveTexture(GL_TEXTURE0);
}

namespace {
    bool isVisible(vec3 middle, float radius, const glm::mat4& viewProj){
        const glm::vec4 q = viewProj * glm::vec4(middle, 1.0f);
        const float r = radius * 2.2f;
        return q.w > -r && std::fabs(q.x) < std::max(q.w, 0.0f) + r && std::fabs(q.y) < std::max(q.w, 0.0f) + r;
    }

    // the bars of a digit that are on, like on an old clock
    int barsOf(int digit){
        static const int bars[] = {0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f};
        return digit < 0 ? 0 : bars[digit % 10];
    }
}

void Race::draw(Shader& shader, const glm::mat4& viewProj, vec3 eye, bool reflected, const std::function<float(vec3)>& sunlit){
    if (!enabled) return;
    if (reflected) return; // no track comes that close to the water
    shader.setBool("isCar", false);
    for (auto& [region, e] : entries){
        if (!e->circuit->exists()) continue;
        // the board: the place in the race, and otherwise how many laps there will be
        const bool here = e.get() == nearest, racing = here && state == RACING;
        shader.setInt("bars", barsOf(racing || (here && state == OVER && playerFinished > 0.0f) ? getPlace() : -1));
        shader.setInt("redLamps", here && state == COUNTING ? lamps : 0);
        // green at the start, then one for every lap that is left
        shader.setInt("greenLamps", !racing || playerFinished > 0.0f ? 0 : time < 2.5f ? 3 : LAPS + 1 - getLap());
        for (size_t i = 0; i < e->props.parts.size(); ++i){
            RaceModels::Props::Part& part = *e->props.parts[i];
            if (glm::distance(eye, part.middle) > (i ? 0.6f * VIEW_DISTANCE : VIEW_DISTANCE) || !isVisible(part.middle, part.radius, viewProj)) continue;
            if (!part.mesh.isReady()) part.mesh.upload();
            shader.setFloat("sunlit", sunlit(part.middle + Y_AXIS * 1.5f));
            shader.setMatrix("model", glm::translate(glm::mat4(1.0f), part.middle));
            part.mesh.draw();
        }
    }
    for (Driver& d : drivers){
        if (!nearest || glm::distance(d.car.getPos(), eye) > CAR_DISTANCE || !isVisible(d.car.getPos(), 2.5f, viewProj)) continue;
        d.sunlit = sunlit(d.car.getPos() + Y_AXIS);
        shader.setFloat("sunlit", d.sunlit);
        drawCar(shader, d.car, d.paint);
    }
}

void Race::drawShadows(Shader& shader, const glm::mat4& viewProj){
    if (!enabled) return;
    for (auto& [region, e] : entries) for (const auto& part : e->props.parts){
        if (!part->mesh.isReady()) part->mesh.upload();
        const glm::vec4 q = viewProj * glm::vec4(part->middle, 1.0f);
        if (std::fabs(q.x) > 1.4f || std::fabs(q.y) > 1.4f) continue;
        shader.setMatrix("model", glm::translate(glm::mat4(1.0f), part->middle));
        part->mesh.draw();
    }
}

void Race::drawCar(Shader& shader, const Buggy& car, vec3 paint){
    if (!model.body.isReady()){
        RaceModels::buildCar(model, directory);
        for (ShapeMesh* m : {&model.body, &model.front, &model.back, &model.steering}) m->upload();
    }
    const glm::mat4 body = car.getMatrix();
    shader.setBool("isCar", true);
    shader.setVec3("paint", paint);
    shader.setFloat("dirt", car.dirt);
    shader.setFloat("brakeLight", car.isBraking() ? 1.0f : 0.0f);
    shader.setBool("lampsWanted", car.lamps);
    shader.setMatrix("model", body);
    model.body.draw();
    glm::mat4 m = glm::rotate(glm::translate(body, RaceModels::STEERING), -RaceModels::STEERING_TILT, X_AXIS);
    shader.setMatrix("model", glm::rotate(m, -4.0f * car.getWheel(0).steer, Z_AXIS));
    model.steering.draw();
    for (int i = 0; i < 4; ++i){
        m = car.getWheelMatrix(i);
        shader.setMatrix("model", i % 2 ? glm::rotate(m, glm::pi<float>(), Y_AXIS) : m);
        (i < 2 ? model.front : model.back).draw();
    }
    shader.setBool("isCar", false);
}

void Race::drawCars(Shader& shader, const glm::mat4& viewProj, vec3 center, float radius){
    for (const Driver& d : drivers) if (nearest && glm::distance(d.car.getPos(), center) < radius) drawCar(shader, d.car, d.paint);
}

bool Race::isAnybody(vec3 center, float radius) const{
    return enabled && nearest && std::any_of(drivers.begin(), drivers.end(), [&](const Driver& d){ return d.car.isPlaced() && glm::distance(d.car.getPos(), center) < radius; });
}

// He sits there like in a saddle: the hips, the hands and the feet are held, the rest follows
void Race::drawDriver(Shader& shader, Gaucho& rider, const Buggy& car, glm::vec4 poncho){
    if (!pose) pose = std::make_unique<GauchoPose>(rider.newPose());
    using namespace RaceModels;
    const float turn = -4.0f * car.getWheel(0).steer;
    const glm::mat4 wheel = glm::rotate(glm::rotate(glm::translate(glm::mat4(1.0f), STEERING), -STEERING_TILT, X_AXIS), glm::clamp(turn, -1.2f, 1.2f), Z_AXIS);
    GauchoPose::Saddle s;
    s.hips = SEAT_AT + vec3(0.0f, 0.10f, 0.0f);
    const float gas = car.getGas();
    for (int i = 0; i < 2; ++i){
        const float side = i ? 1.0f : -1.0f;
        s.hand[i] = vec3(wheel * glm::vec4(0.155f * side, 0.03f, 0.055f, 1.0f));
        s.foot[i] = SEAT_AT + vec3(0.13f * side, -0.02f, -0.80f - (i ? 0.05f * std::max(gas, 0.0f) : 0.05f * std::max(-gas, 0.0f)));
        s.knee[i] = SEAT_AT + vec3(0.17f * side, 0.36f, -0.42f);
    }
    s.breast = s.hips + vec3(0.0f, 0.4f, 0.0f);
    pose->place({}, [](vec2){ return 0.0f; });
    pose->update(1e-3f, {}, [](vec2){ return 0.0f; }, 1.0f, s, -1.0f);
    rider.drawAs(shader, car.getMatrix(), pose->getMatrices(), poncho);
}

void Race::drawPeople(Shader& shader, Gaucho& rider, vec3 center, float radius, const std::function<void(const Driver&)>& light){
    if (!enabled || !nearest) return;
    for (const Driver& d : drivers){
        if (!d.car.isPlaced() || glm::distance(d.car.getPos(), center) >= radius) continue;
        if (light) light(d);
        drawDriver(shader, rider, d.car, d.poncho);
    }
}
