#include "herds.h"
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>

namespace {
    const float CRUMB = 1.5f;                     // m between the points on the way of the player
    const size_t CRUMBS = 160;
    const float COMFORT = 13.0f;                  // so close may somebody come whom they don't know

    glm::vec2 flat(glm::vec3 p){ return {p.x, p.z}; }
    glm::vec2 towards(float a){ return {std::cos(a), std::sin(a)}; }
}

Herds::Herds(const std::string& directory, float waterHeight, World w)
    :directory(directory), waterHeight(waterHeight), world(std::move(w)) {}

glm::vec2 Herds::Herd::middle() const{
    glm::vec2 sum(0.0f);
    for (const Wild& w : horses) sum += w.at();
    return sum / (float)std::max(horses.size(), (size_t)1);
}

// ------------------------------------------------------------------------- where they live

bool Herds::findHome(glm::ivec2 cell, glm::vec2& home) const{
    std::mt19937 dice((unsigned)cell.x * 73856093u ^ (unsigned)cell.y * 19349663u ^ 77u);
    auto next = [&]{ return (float)(dice() >> 8) / 16777216.0f; }; // the same with every compiler
    if (next() > 0.8f) return false;
    // the widest meadow of a few
    float best = 0.0f;
    for (int i = 0; i < 90 && best < 1.0f; ++i){
        const glm::vec2 p = (glm::vec2(cell) + 0.08f + 0.84f * glm::vec2(next(), next())) * CELL;
        if (!world.isMeadow(p)) continue;
        int open = 0;
        for (int k = 0; k < 16; ++k) open += world.isMeadow(p + (k < 8 ? 9.0f : 19.0f) * towards(k * 0.25f * glm::pi<float>()));
        const float room = open / 16.0f;
        if (room >= 0.7f && room > best){ best = room; home = p; }
    }
    return best > 0.0f;
}

std::unique_ptr<Herds::Herd> Herds::create(Cell cell, glm::vec2 home, bool atHome){
    std::mt19937 dice((unsigned)cell.first * 19349663u ^ (unsigned)cell.second * 83492791u ^ 5u);
    auto next = [&](int n){ return (int)((dice() >> 8) % (unsigned)n); };
    auto herd = std::make_unique<Herd>();
    herd->cell = cell;
    herd->home = home;
    herd->change = random(40.0f, 120.0f);
    const int count = FEWEST + next(MOST - FEWEST + 1), foals = count >= 5 ? 1 + next(2) : next(2);
    // One knows the lead horse by its color: light or black
    static const int leaders[] = {7, 3, 0, 2}, others[] = {4, 5, 1, 6, 0, 4};
    for (int i = 0; i < count; ++i){
        Wild w;
        glm::vec2 p = home;
        bool found = false;
        for (int k = 0; k < 30 && !found; ++k){
            p = home + random(2.0f, atHome ? world.pasture.radius : 7.0f + 0.3f * k) * towards(random(0.0f, glm::two_pi<float>()));
            found = atHome ? isGrass(p) : world.isMeadow(p);
            for (const Wild& other : herd->horses) found &= glm::distance(other.at(), p) > 3.0f;
            around.clear();
            if (found && world.obstacles) world.obstacles({p.x, world.ground(p, -1e6f), p.y}, 2.0f, around);
            for (const Boat::Obstacle& o : around) found &= glm::distance(o.a, o.b) > 0.5f || glm::distance(o.a, p) > 1.8f;
        }
        if (!found) continue;
        auto height = std::make_shared<float>(-1e6f); // of its feet, for the ground below them
        w.horse = std::make_unique<Horse>(directory, waterHeight, [this, height](glm::vec2 q){ return world.ground(q, *height); });
        Horse& horse = *w.horse;
        horse.saddled = false;
        horse.swiftness = 1.15f; // nobody sits on it
        horse.agility = 1.7f;
        const bool foal = i >= count - foals && herd->horses.size() >= 2;
        horse.size = foal ? 0.60f + 0.02f * next(5) : herd->horses.empty() ? 1.0f : 0.93f + 0.01f * next(6);
        horse.colors = Horse::coats()[herd->horses.empty() ? leaders[next(4)] : others[next(6)]];
        if (foal) w.mother = 1 + next((int)herd->horses.size() - 1);
        horse.place(p, random(0.0f, 360.0f));
        *height = horse.getPos().y;
        w.feet = height;
        w.goal = w.next = w.last = p;
        w.pause = random(0.0f, 25.0f);
        // two next to each other while they run
        const int n = (int)herd->horses.size();
        w.place = n == 0 ? glm::vec2(0.0f) : glm::vec2((n % 2 ? -1.0f : 1.0f) * random(1.5f, 3.0f), 3.3f * (float)((n + 1) / 2) + random(-0.6f, 0.6f));
        w.late = random(0.0f, 0.9f);
        herd->horses.push_back(std::move(w));
    }
    return herd;
}

bool Herds::isAwake(const Herd& herd) const{
    return !herd.horses.empty() && glm::distance(herd.middle(), flat(camera)) < GONE;
}

// At most one in every update, it takes a moment
bool Herds::appear(glm::vec3 camera){
    const glm::vec2 here = flat(camera);
    // those on the pasture, one herd after the other
    const Pasture& pasture = world.pasture;
    if (pasture.contains && glm::distance(here, pasture.middle) < NEAR && world.isKnown(pasture.middle)){
        const Herd* there = findPasture();
        for (Cell cell : settled){
            if (there && std::find(there->from.begin(), there->from.end(), cell) != there->from.end()) continue;
            bringHome(create(cell, pasture.middle, true));
            return true;
        }
    }
    const glm::ivec2 middle(glm::floor(here / CELL));
    for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x){
        const Cell cell(middle.x + x, middle.y + y);
        if (isSettled(cell)) continue;
        const glm::vec2 corner = glm::vec2(cell.first, cell.second) * CELL;
        if (glm::distance(here, glm::clamp(here, corner, corner + CELL)) > NEAR) continue;
        auto it = homes.find(cell);
        if (it == homes.end()){
            if (!isKnown(cell)) continue;
            glm::vec2 home(0.0f);
            const bool found = findHome({cell.first, cell.second}, home);
            homes[cell] = {found, home};
            return true;
        }
        if (!it->second.first || glm::distance(it->second.second, here) > NEAR) continue;
        if (std::any_of(herds.begin(), herds.end(), [&](const std::unique_ptr<Herd>& h){ return h->cell == cell; })) continue;
        std::unique_ptr<Herd> herd = create(cell, it->second.second);
        if ((int)herd->horses.size() < 3) it->second.first = false; // no room between the trees
        else herds.push_back(std::move(herd));
        return true;
    }
    return false;
}

// ------------------------------------------------------------------------- the pasture

bool Herds::isSettled(Cell cell) const{ return std::find(settled.begin(), settled.end(), cell) != settled.end(); }

Herds::Herd* Herds::findPasture(){
    for (const std::unique_ptr<Herd>& h : herds) if (h->mood == HOME) return h.get();
    return nullptr;
}

bool Herds::isFollowed() const{
    return std::any_of(herds.begin(), herds.end(), [](const std::unique_ptr<Herd>& h){ return h->mood == TAME && h->follows; });
}

void Herds::settle(const std::vector<Cell>& cells){
    for (Cell cell : cells) if (!isSettled(cell)) settled.push_back(cell);
    herds.erase(std::remove_if(herds.begin(), herds.end(), [&](const std::unique_ptr<Herd>& h){ return h->mood != HOME && isSettled(h->cell); }), herds.end());
}

void Herds::release(){
    settled.clear();
    herds.erase(std::remove_if(herds.begin(), herds.end(), [](const std::unique_ptr<Herd>& h){ return h->mood == HOME; }), herds.end());
}

bool Herds::isGrass(glm::vec2 p){
    if (!world.pasture.contains(p, 1.7f) || !world.isPassable(p)) return false;
    around.clear();
    if (world.obstacles) world.obstacles({p.x, world.ground(p, -1e6f), p.y}, 1.0f, around);
    for (const Boat::Obstacle& o : around){ // some of them are further away
        const glm::vec2 d = o.b - o.a, closest = o.a + d * glm::clamp(glm::dot(p - o.a, d) / std::max(glm::dot(d, d), 1e-6f), 0.0f, 1.0f);
        if (glm::distance(p, closest) < o.radius + 1.0f) return false;
    }
    return true;
}

// He is on the pasture, and most of them are too. The others know the way
bool Herds::hasArrived(const Herd& herd, const Player& player) const{
    const auto& contains = world.pasture.contains;
    if (!contains || herd.mood != TAME || !player.onLand() || !contains(flat(player.position), 0.5f)) return false;
    size_t there = 0, close = 0;
    for (const Wild& w : herd.horses){
        there += contains(w.at(), 0.0f);
        close += glm::distance(w.at(), flat(player.position)) < 40.0f;
    }
    if (2 * there < herd.horses.size() || close < herd.horses.size()) return false;
    size_t all = herd.horses.size();
    for (const std::unique_ptr<Herd>& h : herds) if (h->mood == HOME) all += h->horses.size();
    return all <= (size_t)MOST_AT_HOME;
}

void Herds::bringHome(std::unique_ptr<Herd> herd){
    if (!isSettled(herd->cell)) settled.push_back(herd->cell);
    for (Wild& w : herd->horses){
        w.going = false;
        w.goal = w.next = w.at();
        w.pause = random(1.0f, 12.0f);
        w.stuck = 0.0f;
        w.known = false;
    }
    if (Herd* there = findPasture()){
        const int before = (int)there->horses.size();
        there->from.push_back(herd->cell);
        for (Wild& w : herd->horses){
            if (w.mother >= 0) w.mother += before;
            there->horses.push_back(std::move(w));
        }
        return;
    }
    herd->from = {herd->cell};
    herd->cell = {AT_HOME, AT_HOME};
    herd->mood = HOME;
    herd->trust = 1.0f;
    herd->nervous = 0.0f;
    herd->follows = herd->rests = herd->comes = false;
    herd->home = world.pasture.middle;
    herds.push_back(std::move(herd));
}

void Herds::enter(Herd& herd, Wild& w, float dt){
    const Pasture& p = world.pasture;
    const glm::vec2 in = glm::normalize(p.inside - p.outside), way = w.at() - p.outside;
    const float along = glm::dot(way, in), aside = std::fabs(way.x * in.y - way.y * in.x);
    w.outside += dt;
    w.goal = along > -2.5f && aside < 1.5f ? p.inside + in * 5.0f : p.outside;
    w.going = true;
    w.pace = 2.6f;
    w.pause = random(0.5f, 4.0f);
    // it doesn't find the way: when nobody looks, it is there
    if (w.outside > 14.0f && isHidden(w.at()) && isHidden(p.inside)) for (int i = 0; i < 20; ++i){
        const glm::vec2 q = p.middle + random(0.0f, p.radius) * towards(random(0.0f, glm::two_pi<float>()));
        if (!isGrass(q)) continue;
        *w.feet = -1e6f;
        w.horse->place(q, random(0.0f, 360.0f));
        w.goal = w.next = q;
        w.going = false;
        return;
    }
}

bool Herds::isKnown(Cell cell) const{
    bool known = true;
    for (int i = 0; i < 4; ++i) known &= world.isKnown(CELL * glm::vec2(cell.first + (i % 2 ? 0.75f : 0.25f), cell.second + (i / 2 ? 0.75f : 0.25f)));
    return known;
}

// Where the next herds live, also one at a time
void Herds::explore(glm::vec3 camera){
    const glm::ivec2 middle(glm::floor(flat(camera) / CELL));
    if (guesses.size() > 400) guesses.clear();
    for (int y = -2; y <= 2; ++y) for (int x = -2; x <= 2; ++x){
        const Cell cell(middle.x + x, middle.y + y);
        if (homes.count(cell) || guesses.count(cell) || isSettled(cell) || !isKnown(cell)) continue;
        glm::vec2 home(0.0f);
        const bool found = findHome({cell.first, cell.second}, home);
        guesses[cell] = {found, home};
        return;
    }
}

std::vector<Herds::Sight> Herds::findAround(glm::vec2 p, float within) const{
    std::vector<Sight> sights;
    if (!enabled) return sights;
    auto add = [&](glm::vec2 at, bool tame){ if (glm::distance(at, p) < within) sights.push_back({at, tame}); };
    auto isHere = [&](Cell cell){ return std::any_of(herds.begin(), herds.end(), [&](const std::unique_ptr<Herd>& h){ return h->cell == cell; }); };
    for (const std::unique_ptr<Herd>& h : herds) if (!h->horses.empty() && h->mood != HOME) add(h->middle(), h->mood == TAME);
    for (const auto& [cell, home] : homes) if (home.first && !isHere(cell) && !isSettled(cell)) add(home.second, false);
    for (const auto& [cell, home] : guesses) if (home.first && !homes.count(cell) && !isSettled(cell)) add(home.second, false);
    return sights;
}

// ------------------------------------------------------------------------- what they feel

void Herds::update(float dt, glm::vec3 camera, glm::vec3 view, const Player& player){
    this->camera = camera;
    this->view = view;
    steps.clear();
    if (!enabled || dt <= 0.0f) return;
    dt = std::min(dt, 0.1f);
    // the wild ones are back at home the next time. Those who follow him wait where he left them
    herds.erase(std::remove_if(herds.begin(), herds.end(), [&](const std::unique_ptr<Herd>& h){ return h->mood != TAME && !isAwake(*h); }), herds.end());
    if (!appear(camera)) explore(camera);
    rememberWay(player);
    standing = glm::distance(flat(player.position), stood) > 2.0f ? 0.0f : standing + dt;
    if (standing <= 0.0f) stood = flat(player.position);

    int row = 0;
    for (const std::unique_ptr<Herd>& h : herds){
        Herd& herd = *h;
        if (!isAwake(herd)) continue;
        for (Wild& w : herd.horses){
            w.horse->alert = w.horse->getSpeed() > 0.3f;
            w.horse->watch = w.horse->wary = 0.0f;
            w.horse->petted = 0.0f;
            w.known = false;
        }
        if (herd.mood != TAME && herd.mood != HOME) feel(herd, dt, player);
        if (herd.mood == FLEEING) run(herd, dt, player);
        else if (herd.mood == TAME && player.onLand()) follow(herd, dt, player, row);
        else { herd.follows = false; graze(herd, dt, player); }
        if (herd.mood != FLEEING) lead(herd, dt, player);
        for (Wild& w : herd.horses) move(herd, w, dt, player);
    }
    for (size_t i = 0; i < herds.size(); ++i){
        if (!hasArrived(*herds[i], player)) continue;
        std::unique_ptr<Herd> herd = std::move(herds[i]);
        herds.erase(herds.begin() + i);
        bringHome(std::move(herd));
        arrived = true;
        break;
    }
}

void Herds::feel(Herd& herd, float dt, const Player& player){
    glm::vec3 nearest(0.0f);
    float distance = 1e9f;
    for (const Wild& w : herd.horses){
        const float d = glm::distance(w.horse->getPos(), player.position);
        if (d < distance){ distance = d; nearest = w.horse->getPos(); }
    }
    const float speed = glm::length(player.velocity);
    float fright = 0.0f; // how much more nervous they get in a second
    if (player.kind == Player::FLYING) fright = speed > 8.0f ? 1.6f * glm::smoothstep(95.0f, 50.0f, distance) : 0.0f;
    else {
        // The closer he is, the slower he has to be. A walk is always fine
        const float allowed = player.kind == Player::SAILING ? 1.0f + 0.14f * distance : 2.5f + 0.09f * std::max(distance - 3.0f, 0.0f);
        fright = distance < 90.0f ? 0.55f * std::max(speed - allowed, 0.0f) : 0.0f;
    }
    if (fright > 0.0f) herd.nervous = std::min(herd.nervous + std::min(fright, 2.5f) * dt, 1.2f);
    else herd.nervous = std::max(herd.nervous - 0.14f * dt, 0.0f);

    const bool gentle = player.onLand() && fright <= 0.0f && herd.nervous < 0.5f && distance < 28.0f;
    if (gentle && herd.mood != FLEEING)
        herd.trust = std::min(herd.trust + (player.kind == Player::ON_FOOT ? 0.052f : 0.034f) * (1.25f - distance / 28.0f) * dt, 1.0f);
    herd.calm = fright > 0.0f ? 0.0f : herd.calm + dt;

    if (herd.nervous >= 1.0f && (herd.mood != FLEEING || herd.running > 4.0f)){
        if (herd.mood != FLEEING) herd.trust = std::max(herd.trust - 0.3f, 0.0f);
        herd.mood = FLEEING;
        herd.nervous = 0.75f;
        flee(herd, flat(player.position));
    }
    else if (herd.mood == PEACEFUL && (herd.nervous > 0.25f || (player.onLand() && distance < 34.0f && herd.trust < 0.35f))) herd.mood = WARY;
    else if (herd.mood == WARY && herd.nervous < 0.1f && herd.calm > 3.0f && (distance > 40.0f || herd.trust > 0.4f)) herd.mood = PEACEFUL;
}

// Where they have the most room, and away from him
void Herds::flee(Herd& herd, glm::vec2 from){
    const glm::vec2 here = herd.middle(), away = glm::normalize(here - from + 1e-3f);
    herd.running = 0.0f;
    herd.refuge = here;
    float best = -1e9f;
    for (int i = 0; i < 24; ++i){
        const glm::vec2 d = towards(i * glm::two_pi<float>() / 24.0f);
        float room = 0.0f;
        while (room < 130.0f && world.isPassable(here + d * (room + 8.0f))) room += 8.0f;
        const float score = room + 75.0f * glm::dot(d, away) + random(0.0f, 12.0f);
        if (score > best){ best = score; herd.refuge = here + d * std::max(room - 6.0f, 0.0f); }
    }
    // the nearest one to it is the first one
    const glm::vec2 ahead = glm::normalize(herd.refuge - here + 1e-3f);
    std::vector<std::pair<float, size_t>> order;
    for (size_t i = 0; i < herd.horses.size(); ++i) order.push_back({-glm::dot(herd.horses[i].at() - here, ahead), i});
    std::sort(order.begin(), order.end());
    for (size_t n = 0; n < order.size(); ++n){
        Wild& w = herd.horses[order[n].second];
        w.place = {(n % 2 ? -1.0f : 1.0f) * random(1.2f, 3.6f), 3.0f * (float)(n / 2) + random(0.0f, 1.0f)};
        w.late = random(0.0f, 0.7f); // not all of them at the same moment
        w.stuck = 0.0f;
    }
}

void Herds::scare(glm::vec2 from, float within){
    for (const std::unique_ptr<Herd>& h : herds){
        Herd& herd = *h;
        // the ones that follow him know that already
        if (herd.mood == TAME || herd.mood == HOME || herd.horses.empty() || glm::distance(herd.middle(), from) > within) continue;
        if (herd.mood == FLEEING && herd.running < 4.0f) continue;
        herd.trust = std::max(herd.trust - 0.3f, 0.0f);
        herd.mood = FLEEING;
        herd.nervous = 0.9f;
        flee(herd, from);
    }
}

// ------------------------------------------------------------------------- what they do

void Herds::lookAt(Wild& w, glm::vec3 p, float wary){
    const glm::vec2 to = flat(p) - w.at();
    const float side = std::remainder(std::atan2(to.x, -to.y) - w.horse->getBody().heading, glm::two_pi<float>());
    w.horse->alert = true;
    w.horse->wary = wary;
    if (std::fabs(side) < 2.5f) w.horse->watch = side;
}

bool Herds::drinks(glm::vec2 from, float angle, glm::vec2& p) const{
    for (float d = 4.0f; d < 75.0f; d += 1.0f){
        p = from + towards(angle) * d;
        const float depth = waterHeight - world.ground(p, -1e6f);
        if (depth > 0.12f) return depth < 0.5f;
        if (!world.isPassable(p)) return false;
    }
    return false;
}

// to another meadow, or to the water
void Herds::wander(Herd& herd){
    herd.change = random(70.0f, 160.0f);
    const float first = random(0.0f, glm::two_pi<float>());
    if (random(0.0f, 1.0f) < 0.45f){
        for (int i = 0; i < 16; ++i){
            const float a = first + i * glm::two_pi<float>() / 16.0f;
            glm::vec2 p;
            if (!drinks(herd.home, a, p)) continue;
            const glm::vec2 out = towards(a), side(-out.y, out.x);
            int n = 0;
            for (Wild& w : herd.horses){
                // next to each other at the shore
                const float aside = 2.3f * (float)((n + 1) / 2) * (n % 2 ? -1.0f : 1.0f);
                ++n;
                glm::vec2 q;
                if (!drinks(p - out * 10.0f + side * aside, a, q)) continue;
                w.goal = w.next = q;
                w.going = true;
                w.pace = random(1.2f, 1.6f);
                w.pause = random(32.0f, 48.0f);
            }
            return;
        }
    }
    for (int i = 0; i < 16; ++i){
        const glm::vec2 d = towards(first + i * 2.4f);
        const float far = random(22.0f, 45.0f);
        bool open = world.isMeadow(herd.home + d * far);
        for (float t = 6.0f; t < far && open; t += 6.0f) open = world.isPassable(herd.home + d * t);
        if (!open) continue;
        herd.home += d * far;
        for (Wild& w : herd.horses) w.pause = std::min(w.pause, random(0.0f, 9.0f));
        return;
    }
}

void Herds::graze(Herd& herd, float dt, const Player& player){
    const glm::vec2 here = flat(player.position);
    // while they get used to him, they stay where they are
    const bool curious = player.onLand() && herd.trust > 0.1f && glm::distance(herd.middle(), here) < 50.0f;
    if (curious && herd.mood == PEACEFUL && glm::distance(herd.home, here) > 32.0f){
        herd.home = herd.middle();
        for (Wild& w : herd.horses) if (w.mother < 0 && glm::distance(w.goal, here) > std::max(glm::distance(w.at(), here), 32.0f)) w.going = false;
    }
    if (herd.mood == PEACEFUL && !curious && (herd.change -= dt) <= 0.0f) wander(herd);
    const bool atHome = herd.mood == HOME;
    const float comfort = herd.mood == TAME || atHome || !player.onLand() ? 0.0f : COMFORT * (1.0f - glm::smoothstep(0.05f, 0.55f, herd.trust));
    for (size_t i = 0; i < herd.horses.size(); ++i){
        Wild& w = herd.horses[i];
        const float distance = glm::distance(w.at(), here);
        w.pause -= dt * (w.going ? 0.0f : 1.0f);
        if (atHome && !world.pasture.contains(w.at(), 0.0f)){ enter(herd, w, dt); continue; }
        w.outside = 0.0f;
        // --- he is too close, so it goes some steps away from him
        if (distance < comfort && (!w.going || glm::distance(w.goal, here) < comfort)){
            const glm::vec2 away = (w.at() - here) / std::max(distance, 0.1f);
            for (float turn : {0.0f, 0.6f, -0.6f, 1.2f, -1.2f}){
                const glm::vec2 d(away.x * std::cos(turn) - away.y * std::sin(turn), away.x * std::sin(turn) + away.y * std::cos(turn));
                const glm::vec2 p = w.at() + d * (comfort - distance + 5.0f);
                if (!world.isPassable(p)) continue;
                w.goal = p;
                w.going = true;
                w.pace = random(1.5f, 2.2f);
                w.pause = random(6.0f, 14.0f);
                break;
            }
        }
        if (herd.mood == WARY && player.onLand() && distance < 80.0f){
            lookAt(w, player.position, 1.0f);
            if (distance >= comfort + 5.0f && !w.going) continue; // they stand and look at him
        }
        else if (herd.mood == WARY) w.horse->wary = 1.0f, w.horse->alert = true;
        if (w.going || w.pause > 0.0f) continue;
        // --- a few steps to better grass
        const bool foal = w.mother >= 0;
        const glm::vec2 center = foal ? herd.horses[w.mother].at() : atHome ? w.at() : herd.home;
        for (int k = 0; k < 8; ++k){
            const glm::vec2 p = center + (foal ? random(1.8f, 4.0f) : random(2.0f, atHome ? 15.0f : 11.0f)) * towards(random(0.0f, glm::two_pi<float>()));
            bool free = atHome ? isGrass(p) : foal ? world.isPassable(p) : world.isMeadow(p);
            for (const Wild& other : herd.horses) free &= &other == &w || (glm::distance(other.at(), p) > 2.2f && glm::distance(other.goal, p) > 2.2f);
            if (!free) continue;
            w.goal = p;
            w.going = true;
            w.pace = foal && random(0.0f, 1.0f) < 0.4f ? random(3.0f, 4.5f) : random(1.0f, 1.5f);
            break;
        }
        w.pause = foal ? random(8.0f, 24.0f) : random(20.0f, 55.0f);
    }
}

// The first one comes to him when it trusts him, and stands still while he strokes it
void Herds::lead(Herd& herd, float dt, const Player& player){
    Wild& first = herd.horses.front();
    Horse& horse = *first.horse;
    const glm::vec2 here = flat(player.position);
    const float distance = glm::distance(first.at(), here), speed = glm::length(flat(player.velocity));
    for (Wild& w : herd.horses) if (w.horse.get() == player.visits){
        w.going = false;
        w.goal = w.next = w.at();
        w.pause = std::max(w.pause, 4.0f);
        w.horse->alert = true;
        const glm::vec3 nose = w.horse->getDirection();
        if (player.strokes) w.horse->petted = glm::dot(here - w.at(), glm::vec2(-nose.z, nose.x)) > 0.0f ? 1.0f : -1.0f;
        w.horse->watch = w.horse->wary = 0.0f;
        if (player.strokes && &w == &first && herd.mood != TAME && herd.mood != HOME && (herd.stroked += dt) > WON){
            herd.mood = TAME;
            herd.trust = 1.0f;
            herd.follows = herd.rests = false;
        }
        herd.comes = false;
        return;
    }
    if (herd.mood == TAME || herd.mood == HOME) return;
    herd.stroked = std::max(herd.stroked - dt, 0.0f);
    // who sits on a horse has to get off first, so it waits a little further away
    const float closest = player.kind == Player::ON_FOOT ? 2.2f : 4.0f;
    const bool wants = player.onLand() && herd.trust > 0.6f && herd.nervous < 0.2f && distance < 50.0f && std::fabs(horse.getPos().y - player.position.y) < 4.0f;
    herd.comes = wants && (herd.comes ? speed < 2.6f : speed < 0.6f);
    if (!herd.comes) return;
    lookAt(first, player.position, 0.35f);
    first.pause = 10.0f;
    first.going = distance > closest + (first.going ? 0.0f : 1.2f);
    first.pace = distance > 9.0f ? 1.8f : 1.15f;
    first.goal = first.going ? here : first.at();
}

void Herds::run(Herd& herd, float dt, const Player& player){
    herd.running += dt;
    const glm::vec2 here = herd.middle(), ahead = glm::normalize(herd.refuge - here + 1e-3f), right(-ahead.y, ahead.x);
    const float threat = glm::distance(here, flat(player.position));
    const bool there = glm::distance(here, herd.refuge) < 14.0f || herd.running > 25.0f;
    if (there && threat < 60.0f && herd.nervous > 0.4f && herd.running > 2.0f) flee(herd, flat(player.position));
    else if (there){
        herd.mood = WARY;
        herd.home = herd.refuge;
        herd.calm = 0.0f;
        herd.change = random(50.0f, 110.0f);
        for (Wild& w : herd.horses){
            w.going = false;
            w.pause = random(5.0f, 20.0f);
            w.goal = w.next = w.at();
        }
        return;
    }
    for (Wild& w : herd.horses){
        if (herd.running < w.late){ w.going = false; w.horse->wary = 1.0f; w.horse->alert = true; continue; }
        // everybody at his place, and who is behind runs faster
        const float along = glm::dot(w.at() - here, ahead) + w.place.y;
        w.goal = herd.refuge + right * w.place.x - ahead * w.place.y;
        w.pace = glm::clamp(11.5f - 0.30f * along, 8.5f, 14.0f);
        w.going = true;
    }
}

void Herds::rememberWay(const Player& player){
    if (!player.onLand()){ way.clear(); return; }
    const glm::vec2 here = flat(player.position);
    if (!way.empty() && glm::distance(flat(way.back()), here) > 15.0f) way.clear(); // he was brought somewhere else
    if (!way.empty() && glm::distance(flat(way.back()), here) <= CRUMB) return;
    // He was here before: nobody has to run the same circle. But a bridge can be above the way below it
    for (size_t i = 0; i + 4 < way.size(); ++i)
        if (glm::distance(flat(way[i]), here) < 1.5f * CRUMB && std::fabs(way[i].y - player.position.y) < 2.0f){ way.resize(i + 1); break; }
    way.push_back(player.position);
    if (way.size() > CRUMBS) way.pop_front();
}

glm::vec2 Herds::behind(float far, glm::vec2& along) const{
    along = glm::vec2(0.0f, -1.0f);
    if (way.empty()) return flat(camera);
    if (way.size() == 1) return flat(way[0]);
    for (size_t i = way.size() - 1; i > 0; --i){
        const glm::vec2 a = flat(way[i - 1]), b = flat(way[i]);
        const float length = glm::distance(a, b);
        along = (b - a) / std::max(length, 1e-3f);
        if (far <= length) return b - along * far;
        far -= length;
    }
    return flat(way.front());
}

bool Herds::isHidden(glm::vec2 p) const{
    const glm::vec2 to = p - flat(camera);
    return glm::length(to) > 90.0f || glm::dot(glm::normalize(to + 1e-3f), glm::normalize(flat(view) + 1e-3f)) < 0.2f;
}

// On the way where he was, so they come over every bridge. When he rests, they graze around him
void Herds::follow(Herd& herd, float dt, const Player& player, int& row){
    const glm::vec2 here = flat(player.position), nearest = herd.horses.front().at();
    if (!herd.follows){
        float closest = 1e9f;
        for (const Wild& w : herd.horses) closest = std::min(closest, glm::distance(w.at(), here));
        if (closest > 45.0f){ herd.rests = false; graze(herd, dt, player); return; }
        herd.follows = true;
        herd.rests = glm::distance(nearest, here) < 14.0f;
        herd.home = here;
    }
    if (herd.rests && glm::distance(here, herd.home) > 9.0f) herd.rests = false;
    else if (!herd.rests && standing > 3.5f && (standing > 20.0f || std::all_of(herd.horses.begin(), herd.horses.end(), [&](const Wild& w){ return glm::distance(w.at(), here) < 24.0f; }))){
        herd.rests = true;
        herd.home = here;
        for (Wild& w : herd.horses){ w.pause = random(0.5f, 7.0f); w.going = false; w.goal = w.next = w.at(); }
    }
    if (herd.rests){
        graze(herd, dt, player);
        // who is still far away comes closer
        for (Wild& w : herd.horses) if (glm::distance(w.at(), here) > 20.0f && (!w.going || glm::distance(w.goal, here) > 16.0f)){
            w.goal = here + glm::normalize(w.at() - here) * random(6.0f, 12.0f);
            w.going = true;
            w.pace = 4.0f;
        }
        return;
    }

    const float speed = glm::length(flat(player.velocity));
    for (size_t i = 0; i < herd.horses.size(); ++i, ++row){
        Wild& w = herd.horses[i];
        const float far = 4.6f + 3.1f * (float)(row / 2) + w.late;
        glm::vec2 along, ahead;
        const glm::vec2 middle = behind(far, along), right(-along.y, along.x);
        // next to each other only where there is room for that. Not on a bridge
        const float feet = w.horse->getPos().y;
        auto beside = [&](glm::vec2 m, glm::vec2 side){
            const glm::vec2 p = m + side * (row % 2 ? -1.0f : 1.0f) * (1.3f + 0.5f * w.late);
            const float height = world.ground(m, feet), there = world.ground(p, feet);
            // and not through the water when he rode next to it, that is slow
            return std::fabs(there - height) < 0.9f && there > std::min(height, waterHeight) - 0.05f ? p : m;
        };
        glm::vec2 goal = beside(middle, right);
        const glm::vec2 to = goal - w.at();
        const float distance = glm::length(to);
        float pace;
        if (distance > 9.0f){
            // along his way, from the point that is the nearest one to it
            size_t near = 0;
            float best = 1e9f;
            for (size_t k = 0; k < way.size(); ++k){
                const float d = glm::distance(flat(way[k]), w.at());
                if (d <= best){ best = d; near = k; }
            }
            const size_t last = way.size() - std::min(way.size(), (size_t)(far / CRUMB) + 1);
            goal = beside(flat(way[std::min(near + 4 + (size_t)(0.5f * std::fabs(w.horse->getSpeed())), std::max(last, near))]), right);
            if (near >= last) goal = middle;
            w.known = best < 4.0f;
            pace = speed + 0.45f * (distance - 1.0f);
        }
        else {
            const float left = glm::dot(to, along);
            w.known = true;
            pace = speed + 0.9f * left;
            goal += along * (2.0f + 0.5f * speed);
            if (speed < 0.4f && distance < 1.2f) pace = 0.0f;
        }
        w.pace = glm::clamp(pace, 0.0f, 15.0f);
        w.going = w.pace > 0.25f;
        w.goal = goal;

        // --- it doesn't get through: when nobody looks, it is on his way again
        if (glm::distance(w.at(), w.last) > 2.0f || distance < 12.0f){ w.last = w.at(); w.stuck = 0.0f; }
        else if ((w.stuck += dt) > 5.0f && isHidden(middle) && isHidden(w.at())){
            *w.feet = player.position.y;
            w.horse->place(middle, glm::degrees(std::atan2(along.x, -along.y)));
            w.stuck = 0.0f;
        }
    }
}

// ------------------------------------------------------------------------- how they move

// Straight there, or around what is in between
void Herds::walkTo(Wild& w, glm::vec2 goal, float speed){
    const glm::vec2 at = w.at(), to = goal - at;
    const float distance = glm::length(to);
    if (w.look <= 0.0f){
        w.look = 0.35f;
        w.next = goal;
        const float far = w.known ? 0.0f : std::min(distance, 5.0f + 0.8f * std::fabs(w.horse->getSpeed()));
        if (far > 3.0f){
            const float straight = std::atan2(to.y, to.x);
            for (float turn : {0.0f, 0.45f, -0.45f, 0.9f, -0.9f, 1.5f, -1.5f, 2.2f, -2.2f}){
                const glm::vec2 d = towards(straight + turn);
                if (!world.isPassable(at + d * far) || !world.isPassable(at + d * far * 0.5f)) continue;
                if (turn != 0.0f) w.next = at + d * far;
                break;
            }
        }
    }
    w.horse->goTo(w.next == goal || distance < 3.0f ? goal : w.next, speed);
}

void Herds::move(Herd& herd, Wild& w, float dt, const Player& player){
    Horse& horse = *w.horse;
    const glm::vec2 at = w.at(), here = flat(player.position), nose = flat(horse.getDirection());
    const float away = glm::distance(horse.getPos(), camera), distance = glm::distance(at, here);
    w.look -= dt;

    // --- what is in the way
    horse.obstacles.clear();
    if ((w.going || horse.getSpeed() > 0.3f) && away < 220.0f && world.obstacles) world.obstacles(horse.getPos(), 3.0f + 1.1f * std::fabs(horse.getSpeed()), horse.obstacles);
    float pace = w.pace;
    glm::vec2 aside(0.0f);
    const glm::vec2 right(-nose.y, nose.x);
    for (const Wild& other : herd.horses){
        if (&other == &w) continue;
        const glm::vec2 q = other.at(), to = q - at, n = flat(other.horse->getDirection());
        if (glm::length(to) > 6.0f) continue;
        const float s = other.horse->size;
        horse.obstacles.push_back({q + n * 0.9f * s, q - n * 0.8f * s, 0.30f * s});
        const float ahead = glm::dot(to, nose), across = glm::dot(to, right);
        if (std::fabs(across) < 1.5f && ahead > -1.5f && ahead < 4.5f) aside -= right * (across > 0.0f ? 1.0f : -1.0f) * (1.5f - std::fabs(across));
        if (ahead > 0.0f && ahead < 3.4f && std::fabs(across) < 0.8f) pace = std::min(pace, std::max(other.horse->getSpeed() - 0.3f, 0.6f));
    }
    if (player.onLand() && distance < 14.0f){
        const float half = player.kind == Player::RIDING ? 1.1f : 0.0f;
        if (&horse != player.visits) horse.obstacles.push_back({here + player.ahead * half, here - player.ahead * half, 0.42f});
        const glm::vec2 to = here - at;
        const float ahead = glm::dot(to, nose), across = glm::dot(to, right);
        if (!herd.comes && ahead > 0.0f && ahead < 5.0f && std::fabs(across) < 1.8f) aside -= right * (across > 0.0f ? 1.0f : -1.0f) * 2.2f;
        const bool comes = herd.comes && &w == &herd.horses.front();
        if (!comes && ahead > 0.0f && ahead < 2.8f + 0.25f * horse.getSpeed() && std::fabs(across) < 1.0f && glm::dot(flat(player.velocity), nose) < pace) pace = 0.0f;
    }
    if (player.horse && player.kind == Player::ON_FOOT){
        const glm::vec2 q = flat(player.horse->getPos()), n = flat(player.horse->getDirection());
        if (glm::distance(q, at) < 9.0f) horse.obstacles.push_back({q + n * 1.1f, q - n * 0.9f, 0.40f});
    }

    // --- there
    const float left = glm::distance(at, w.goal);
    const bool stops = herd.mood != FLEEING && !(herd.follows && !herd.rests);
    if (w.going && stops && (left < 0.9f || (left < 2.5f && horse.getSpeed() < 0.15f && w.stuck > 2.0f))){ w.going = false; w.stuck = 0.0f; }
    if (stops){
        w.stuck = w.going && horse.getSpeed() < 0.2f ? w.stuck + dt : 0.0f;
        if (w.stuck > 7.0f){ w.going = false; w.stuck = 0.0f; w.pause = std::min(w.pause, 5.0f); }
        pace = std::min(pace, 0.7f + 0.5f * left);
    }
    if (w.going && pace > 0.0f) walkTo(w, w.goal + aside, pace);
    else horse.steer(horse.getSpeed() > 0.05f ? -0.6f : 0.0f, 0.0f);

    horse.update(dt);
    *w.feet = horse.getPos().y;
    HorsePose::Step step;
    while (horse.stepped(step))
        if (away < 60.0f) steps.push_back({step.position, horse.getGroundNormal(), nose * horse.getSpeed(), step.strength, step.ago});

    w.measure -= dt;
    if (w.measure <= 0.0f){
        w.measure = random(0.5f, 0.9f);
        w.sunlit = world.sunlit ? world.sunlit(horse.getPos() + glm::vec3(0.0f, 1.5f, 0.0f)) : 1.0f;
    }
}

bool Herds::stepped(Step& step){
    if (steps.empty()) return false;
    step = steps.back();
    steps.pop_back();
    return true;
}

// ------------------------------------------------------------------------- for the others

void Herds::forEach(const std::function<void(Wild&)>& f){
    if (!enabled) return;
    for (const std::unique_ptr<Herd>& herd : herds)
        if (isAwake(*herd)) for (Wild& w : herd->horses) f(w);
}

void Herds::findObstacles(glm::vec2 p, float within, std::vector<Boat::Obstacle>& obstacles) const{
    if (!enabled) return;
    for (const std::unique_ptr<Herd>& herd : herds) for (const Wild& w : herd->horses){
        const glm::vec2 q = w.at(), nose = flat(w.horse->getDirection());
        const float s = w.horse->size;
        if (glm::distance(q, p) < within + 1.5f) obstacles.push_back({q + nose * 1.1f * s, q - nose * 0.9f * s, 0.36f * s});
    }
}

const Horse* Herds::friendly(glm::vec2 p, float within) const{
    const Horse* best = nullptr;
    if (!enabled) return best;
    for (const std::unique_ptr<Herd>& herd : herds) for (const Wild& w : herd->horses){
        // the foals are too small for his hand
        if (w.mother >= 0 || (herd->mood != TAME && herd->mood != HOME && (&w != &herd->horses.front() || herd->trust < 0.5f || herd->mood == FLEEING))) continue;
        const float d = glm::distance(w.at(), p);
        if (d < within){ within = d; best = w.horse.get(); }
    }
    return best;
}

bool Herds::isAnybody(glm::vec3 center, float radius) const{
    if (!enabled) return false;
    for (const std::unique_ptr<Herd>& herd : herds)
        for (const Wild& w : herd->horses) if (glm::distance(w.horse->getPos(), center) < radius) return true;
    return false;
}

int Herds::detailAt(float distance){ return distance < 24.0f ? 0 : distance < 75.0f ? 1 : 2; }

void Herds::draw(Shader& shader, Horse& model, const glm::mat4& viewProj, glm::vec3 camera, bool reflected, const std::function<void(const Wild&)>& light){
    forEach([&](Wild& w){
        const glm::vec3 p = w.horse->getPos();
        const float distance = glm::distance(p, camera);
        if (distance > (reflected ? 120.0f : SEEN)) return;
        const glm::vec4 q = viewProj * glm::vec4(p + glm::vec3(0.0f, 1.0f, 0.0f), 1.0f);
        if (q.w < -2.5f || std::fabs(q.x) > q.w + 4.5f || std::fabs(q.y) > q.w + 4.5f) return;
        w.horse->shareModel(model);
        light(w);
        w.horse->draw(shader, detailAt(distance) + reflected);
    });
}

void Herds::drawShadows(Shader& shader, Horse& model, glm::vec3 center, float radius){
    forEach([&](Wild& w){
        if (glm::distance(w.horse->getPos(), center) >= radius) return;
        w.horse->shareModel(model);
        w.horse->draw(shader, 1);
    });
}
