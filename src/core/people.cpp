#include "people.h"
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>

namespace {
    const char* NAMES[] = {"fisher", "old_man", "young_man", "woman", "old_woman", "child"};
    glm::vec2 directionOf(float heading){ return {std::sin(heading), -std::cos(heading)}; }
    float headingOf(glm::vec2 way){ return std::atan2(way.x, -way.y); }
    float turnTo(float from, float to){ return std::remainder(to - from, glm::two_pi<float>()); }
}

People::People(const std::string& directory, float waterHeight, World w, unsigned int seed)
    :directory(directory), waterHeight(waterHeight), world(std::move(w)), generator(seed)
{
    for (int i = 0; i < KINDS; ++i) data[i] = HorseModel::share(directory + "/" + NAMES[i] + ".mesh");
    clips = GauchoPose::load(directory + "/people.clips", data[0]->bones.size());
}

People::~People() = default; // it waits for the paths that are still searched

// ------------------------------------------------------------------------- who lives there

People::Person People::create(Kind kind){
    // wool that was dyed at home
    const glm::vec3 wool[] = {{0.70f, 0.66f, 0.56f}, {0.10f, 0.15f, 0.25f}, {0.34f, 0.075f, 0.05f}, {0.17f, 0.22f, 0.13f},
                              {0.42f, 0.27f, 0.10f}, {0.30f, 0.31f, 0.32f}, {0.16f, 0.105f, 0.07f}, {0.20f, 0.30f, 0.36f}};
    const glm::vec3 trousers[] = {{0.11f, 0.095f, 0.08f}, {0.075f, 0.085f, 0.11f}, {0.17f, 0.145f, 0.11f}, {0.10f, 0.10f, 0.10f}};
    const glm::vec3 skirts[] = {{0.16f, 0.055f, 0.045f}, {0.075f, 0.10f, 0.16f}, {0.13f, 0.12f, 0.10f}, {0.10f, 0.13f, 0.085f}, {0.24f, 0.18f, 0.11f}};
    auto pick = [this](const glm::vec3* list, int count){ return list[(int)random(0.0f, count - 0.01f)] * random(0.85f, 1.15f); };
    const float speeds[] = {1.35f, 0.95f, 1.45f, 1.25f, 0.85f, 1.25f};
    Person p{kind, pick(wool, 8), kind == WOMAN || kind == OLD_WOMAN ? pick(skirts, 5) : pick(trousers, 4),
             speeds[kind] * random(0.92f, 1.08f), random(0.0f, 1.0f), GauchoPose(data[kind]->bones, clips), {}};
    p.greeted = random(0.0f, 8.0f);
    return p;
}

void People::settle(Crowd& crowd, float outside){
    const int count = std::min((int)crowd.places.size() / 2 + 3, MOST);
    // the first ones are there in every village
    const Kind first[] = {FISHER, WOMAN, OLD_MAN, CHILD, YOUNG_MAN, OLD_WOMAN, FISHER, WOMAN, YOUNG_MAN, CHILD};
    crowd.people.reserve(count);
    for (int i = 0; i < count; ++i) crowd.people.push_back(create(i < 10 ? first[i] : (Kind)(int)random(0.0f, KINDS - 0.01f)));
    // some stay outside longer than others, and children go home first
    std::vector<float> ranks(count);
    for (int i = 0; i < count; ++i) ranks[i] = (i + 0.5f) / count;
    std::shuffle(ranks.begin(), ranks.end(), generator);
    for (int i = 0; i < count; ++i) crowd.people[i].rank = ranks[i];
    for (Person& child : crowd.people)
        if (child.kind == CHILD && child.rank < 0.35f)
            for (Person& p : crowd.people) if (p.kind != CHILD && p.rank >= 0.35f){ std::swap(p.rank, child.rank); break; }
    for (Person& p : crowd.people){
        p.place = (int)random(0.0f, crowd.places.size() - 0.01f);
        const Village::Place& place = crowd.places[p.place];
        p.body.position = {place.position.x, world.ground(place.position), place.position.y};
        p.body.heading = headingOf(place.out);
        if (p.rank > outside){ p.doing = INSIDE; p.left = random(2.0f, 20.0f); continue; }
        // they were already on their way
        chooseGoal(crowd, p, outside);
        if (p.doing == WALKING && !p.way.empty()){
            p.next = (size_t)random(0.0f, p.way.size() - 0.01f);
            const glm::vec2 at = p.way[p.next];
            p.body.position = {at.x, world.ground(at), at.y};
        }
        p.pose.place(p.body, world.ground);
    }
}

// ------------------------------------------------------------------------- what they do

void People::stand(Person& p, float heading, float seconds){
    p.doing = STANDING;
    p.faces = heading;
    p.left = seconds;
    p.way.clear();
    p.partner = -1;
}

bool People::goTo(Crowd& crowd, Person& p, int place){
    const Village::Place& goal = crowd.places[place];
    glm::vec2 from = p.at();
    std::vector<glm::vec2> start;
    if (p.onPier){ // first back to the land
        from = crowd.places[p.place].position;
        start.push_back(from);
    }
    std::vector<glm::vec2> way = crowd.paths->find(from, goal.position);
    if (way.empty()) return false;
    way.insert(way.begin(), start.begin(), start.end());
    if (goal.kind == Village::Place::PIER) way.push_back(goal.inside - goal.out * random(0.0f, 4.0f) + glm::vec2(goal.out.y, -goal.out.x) * random(-0.35f, 0.35f));
    p.way = way;
    p.next = 0;
    p.place = place;
    p.partner = -1;
    p.doing = WALKING;
    p.stuck = 0.0f;
    return true;
}

void People::chooseGoal(Crowd& crowd, Person& p, float outside){
    const bool home = p.rank > outside;
    // maybe somebody stands there and has time
    if (!home && !p.onPier && random(0.0f, 1.0f) < 0.45f){
        for (size_t i = 0; i < crowd.people.size(); ++i){
            Person& other = crowd.people[i];
            if (&other == &p || other.doing != STANDING || other.onPier || other.partner >= 0 || glm::distance(other.at(), p.at()) > 45.0f) continue;
            const glm::vec2 way = p.at() - other.at(), next = other.at() + (glm::length(way) > 0.1f ? glm::normalize(way) : glm::vec2(1.0f, 0.0f)) * 1.15f;
            if (!crowd.paths->isFree(next)) continue;
            const std::vector<glm::vec2> path = crowd.paths->find(p.at(), next);
            if (path.empty()) continue;
            p.way = path;
            p.next = 0;
            p.doing = WALKING;
            p.stuck = 0.0f;
            p.partner = (int)i;
            p.place = -1;
            other.partner = (int)(&p - crowd.people.data());
            other.left = 60.0f; // he sees him coming
            return;
        }
    }
    for (int i = 0; i < 6; ++i){
        const int place = (int)random(0.0f, crowd.places.size() - 0.01f);
        if (place == p.place || (home && crowd.places[place].kind != Village::Place::DOOR)) continue;
        if (goTo(crowd, p, place)) return;
    }
    if (home && p.place >= 0 && crowd.places[p.place].kind == Village::Place::DOOR && goTo(crowd, p, p.place)) return;
    stand(p, p.body.heading, random(4.0f, 10.0f));
}

void People::arrive(Crowd& crowd, Person& p, float outside){
    if (p.partner >= 0){
        Person& other = crowd.people[p.partner];
        if (other.doing == STANDING && glm::distance(other.at(), p.at()) < 2.2f){
            const float seconds = random(14.0f, 34.0f);
            for (Person* a : {&p, &other}){
                a->doing = TALKING;
                a->left = seconds;
                a->way.clear();
                a->faces = headingOf(a == &p ? other.at() - p.at() : p.at() - other.at());
            }
            return;
        }
        other.partner = -1;
        stand(p, p.body.heading, random(1.0f, 4.0f));
        return;
    }
    if (p.place < 0){ stand(p, p.body.heading, random(2.0f, 6.0f)); return; } // the other one has left
    const Village::Place& place = crowd.places[p.place];
    p.onPier = place.kind == Village::Place::PIER;
    if (p.onPier) stand(p, headingOf(place.out) + random(-0.5f, 0.5f), random(20.0f, 60.0f));
    else if (place.kind == Village::Place::DOOR && (p.rank > outside || random(0.0f, 1.0f) < 0.45f)){
        p.doing = ENTERING;
        p.way = {place.inside};
        p.next = 0;
        p.stuck = 0.0f;
    }
    else stand(p, headingOf(place.out) + random(-0.7f, 0.7f), random(6.0f, 22.0f));
}

void People::move(Crowd& crowd, Person& p, float dt, const Player& player, float outside){
    p.left -= dt;
    if (p.doing == INSIDE){
        if (p.left > 0.0f || p.rank > outside) return;
        // out of the door
        const Village::Place& place = crowd.places[p.place];
        const glm::vec2 at = place.kind == Village::Place::DOOR ? place.inside : place.position;
        if (glm::distance(at, glm::vec2(player.position.x, player.position.z)) < 2.0f){ p.left = 3.0f; return; }
        p.body = GauchoPose::Body{};
        p.body.position = {at.x, world.ground(place.position), at.y};
        p.body.heading = headingOf(place.out);
        p.onPier = false;
        p.pose.place(p.body, world.ground);
        chooseGoal(crowd, p, outside);
        if (p.doing == WALKING) p.way.insert(p.way.begin(), place.position);
        return;
    }
    notice(crowd, p, dt, player);
    step(p, dt, player);
    if ((p.doing == WALKING || p.doing == ENTERING) && p.next >= p.way.size()){
        if (p.doing == ENTERING){ p.doing = INSIDE; p.left = random(8.0f, 45.0f); p.way.clear(); }
        else arrive(crowd, p, outside);
    }
    else if (p.stuck > 5.0f){ // something is in the way
        if (p.partner >= 0) crowd.people[p.partner].partner = -1;
        p.stuck = 0.0f;
        p.onPier = false;
        chooseGoal(crowd, p, outside);
    }
    else if (p.doing >= STANDING && (p.left <= 0.0f || (p.rank > outside && p.left > 6.0f && p.partner < 0))){
        if (p.doing == TALKING && p.partner >= 0){ // the other one goes on too
            Person& other = crowd.people[p.partner];
            other.partner = -1;
            other.left = std::min(other.left, random(0.5f, 3.0f));
            if (other.doing == TALKING) other.doing = STANDING;
        }
        else if (p.partner >= 0) crowd.people[p.partner].partner = -1;
        chooseGoal(crowd, p, outside);
    }
}

// They look at the player when he is close, and greet him
void People::notice(Crowd& crowd, Person& p, float dt, const Player& player){
    p.greeted -= dt;
    p.curious -= dt;
    p.answer -= dt;
    const glm::vec2 to = glm::vec2(player.position.x, player.position.z) - p.at();
    const float distance = glm::length(to);
    const bool close = distance < 13.0f && std::fabs(player.position.y - p.body.position.y) < 4.0f;
    if (close){
        const float off = std::fabs(turnTo(p.body.heading, headingOf(to))), speed = glm::length(player.velocity);
        if (off < 1.7f && p.doing != TALKING) p.pose.look(player.position + glm::vec3(0.0f, player.half > 0.5f ? 2.5f : 1.6f, 0.0f));
        p.toPlayer = headingOf(to);
        if (player.greets && p.answer <= 0.0f && p.answered && p.greeted < 26.0f && p.doing != ENTERING){
            p.answer = random(3.0f, 3.8f);
            p.greeted = random(30.0f, 60.0f);
            p.answered = false;
        }
        if (!p.answered && off < 0.9f){
            p.pose.wave();
            p.answered = true;
        }
        if (off < 1.5f && p.doing != ENTERING && distance < 9.0f && p.greeted <= 0.0f){
            p.pose.wave();
            p.greeted = random(30.0f, 60.0f);
        }
        // a horse comes: out of the way
        if (p.dodging <= 0.0f && speed > 2.6f && distance < 2.5f + 1.3f * speed){
            const glm::vec2 dir = player.velocity / speed;
            const float ahead = -glm::dot(to, dir), aside = -to.x * -dir.y - to.y * dir.x; // how far he stands to the right of its way
            if (ahead > 0.0f && std::fabs(aside) < 1.6f){
                p.dodge = glm::vec2(-dir.y, dir.x) * (aside >= 0.0f ? 1.0f : -1.0f);
                p.dodging = 0.9f;
                if (p.doing == TALKING || p.doing == WATCHING){ if (p.partner >= 0){ crowd.people[p.partner].partner = -1; } p.partner = -1; p.doing = STANDING; p.left = std::max(p.left, 2.0f); }
            }
        }
        // children like horses
        if (p.kind == CHILD && !p.onPier && !p.waits && p.curious < -20.0f && player.half > 0.5f && speed < 1.0f && (p.doing == STANDING || p.doing == WALKING) && p.partner < 0){
            const glm::vec2 goal = p.at() + to * std::max(1.0f - 2.6f / std::max(distance, 0.1f), 0.0f);
            const std::vector<glm::vec2> way = crowd.paths->isFree(goal) ? crowd.paths->find(p.at(), goal) : std::vector<glm::vec2>();
            p.curious = random(16.0f, 28.0f);
            if (!way.empty()){ p.doing = WATCHING; p.way = way; p.next = 0; p.left = p.curious; }
        }
        if (p.doing == WATCHING && p.next >= p.way.size()) p.faces = headingOf(to);
    }
    else if (p.doing == WATCHING) p.left = std::min(p.left, 1.0f); // it is gone
    if (p.answer <= 0.0f) p.answered = true;
}

void People::step(Person& p, float dt, const Player& player){
    auto approach = [dt](float rate){ return 1.0f - std::exp(-rate * dt); };
    const float away = glm::distance(p.body.position, camera);
    glm::vec2 at = p.at();

    // --- where to
    float wanted = 0.0f, heading = p.faces;
    const bool walks = p.doing == WALKING || p.doing == ENTERING || p.doing == WATCHING;
    while (walks && p.next < p.way.size() && glm::distance(p.way[p.next], at) < (p.next + 1 < p.way.size() ? 0.7f : p.doing == ENTERING ? 0.25f : 0.35f)) ++p.next;
    if (p.dodging > 0.0f){
        p.dodging -= dt;
        heading = headingOf(p.dodge);
        wanted = 2.6f;
    }
    else if (p.answer > 0.0f && p.doing != ENTERING) heading = p.toPlayer;
    else if (walks && p.next < p.way.size()){
        const glm::vec2 way = p.way[p.next] - at;
        heading = headingOf(way);
        // children never walk when they can run
        wanted = p.speed * (p.kind == CHILD && (p.doing == WATCHING || (p.way.size() - p.next > 6 && std::fmod(p.rank * 10.0f + p.next * 0.04f, 1.0f) < 0.6f)) ? 2.3f : 1.0f);
        if (p.next + 1 == p.way.size()) wanted = std::min(wanted, 0.35f + 1.6f * glm::length(way));
        // not into the player
        const glm::vec2 to = glm::vec2(player.position.x, player.position.z) - at;
        const float distance = glm::length(to);
        if (distance < 1.5f + player.half && glm::dot(to, directionOf(heading)) > 0.75f * distance && glm::length(player.velocity) < 2.0f) heading += (glm::dot(to, glm::vec2(-directionOf(heading).y, directionOf(heading).x)) > 0.0f ? -1.0f : 1.0f) * 0.9f;
    }

    // --- trees and rocks, sometimes looked up again
    p.measure -= dt;
    if (p.measure <= 0.0f){
        p.measure = random(0.4f, 0.8f);
        p.sunlit = world.sunlit ? world.sunlit(p.body.position + glm::vec3(0.0f, 1.2f, 0.0f)) : 1.0f;
        p.around.clear();
        if (world.obstacles && walks && !p.onPier && away < 80.0f) world.obstacles(at, p.around);
    }

    const float off = turnTo(p.body.heading, heading);
    wanted *= glm::mix(1.0f, 0.1f, glm::smoothstep(0.7f, 2.0f, std::fabs(off)));
    const float turn = std::fabs(off) < 0.03f ? 0.0f : glm::clamp(off * (wanted > 0.0f || p.body.speed > 0.2f ? 6.0f : 3.0f), -3.6f, 3.6f);
    p.body.turn += (turn - p.body.turn) * approach(12.0f);
    p.body.heading = std::remainder(p.body.heading + p.body.turn * dt, glm::two_pi<float>());
    p.body.speed += glm::clamp(wanted - p.body.speed, -5.0f * dt, 3.5f * dt);
    glm::vec2 velocity = directionOf(p.body.heading) * p.body.speed;
    const glm::vec2 before = at;
    at += velocity * dt;

    auto push = [&](glm::vec2 a, glm::vec2 b, float closest){
        const glm::vec2 line = b - a;
        const float t = glm::clamp(glm::dot(at - a, line) / std::max(glm::dot(line, line), 1e-4f), 0.0f, 1.0f);
        const glm::vec2 out = at - (a + line * t);
        const float d = glm::length(out);
        if (d < closest && d > 1e-3f) at += out / d * std::min(closest - d, 2.0f * dt);
    };
    if (p.doing != ENTERING) for (const Boat::Obstacle& o : p.around) push(o.a, o.b, o.radius + 0.28f);
    if (!p.waits && !p.onPier && std::fabs(player.position.y - p.body.position.y) < 2.0f){
        const glm::vec2 q(player.position.x, player.position.z);
        push(q + player.ahead * player.half, q - player.ahead * player.half, player.half > 0.5f ? 0.75f : 0.55f);
    }
    if (wanted > 0.5f) p.stuck = glm::distance(at, before) < 0.25f * wanted * dt ? p.stuck + dt : std::max(p.stuck - dt, 0.0f);

    // --- on the ground. Far away nobody sees whether the feet are exactly on it
    p.body.position.x = at.x;
    p.body.position.z = at.y;
    const float moved = glm::distance(at, before);
    if (moved > 1e-5f || away < 40.0f){
        const float height = p.doing == ENTERING ? p.body.position.y : world.ground(at);
        p.body.position.y = std::fabs(height - p.body.position.y) > 0.6f ? height : p.body.position.y + (height - p.body.position.y) * approach(12.0f);
    }
    if (p.doing == TALKING && std::sin(p.left * 0.55f + (p.partner >= 0 && p.rank > 0.5f ? 0.0f : 3.0f)) > -0.35f) p.pose.talk();
    if (away > 1.2f * SEEN) return;
    const float y = p.body.position.y;
    if (away < 40.0f && p.doing != ENTERING) p.pose.update(dt, p.body, world.ground);
    else p.pose.update(dt, p.body, [y](glm::vec2){ return y; });
    GauchoPose::Step s;
    while (p.pose.stepped(s)) if (away < 22.0f) steps.push_back({s.position, 0.5f * s.strength});
    if (steps.size() > 16) steps.erase(steps.begin(), steps.end() - 16);
}

void People::update(float dt, glm::vec3 camera, const Player& player, float outside){
    this->camera = camera;
    if (!enabled || clips.size() < 3){ crowds.clear(); waiting.clear(); station = glm::vec2(1e9f); return; }
    if (dt <= 0.0f) return;
    dt = std::min(dt, 0.1f);
    const glm::vec2 here(camera.x, camera.z);

    // --- the villages around
    for (auto it = crowds.begin(); it != crowds.end();){
        const bool working = it->second.pending.valid() && it->second.pending.wait_for(std::chrono::seconds(0)) != std::future_status::ready;
        it = !working && glm::distance(it->second.center, here) > GONE ? crowds.erase(it) : std::next(it);
    }
    const glm::ivec2 cell(glm::floor(here / Village::CELL));
    for (int i = 0; i < 9; ++i){
        const glm::ivec2 c = cell + glm::ivec2(i % 3 - 1, i / 3 - 1);
        if (crowds.count({c.x, c.y}) || busy()) continue;
        const Village* v = world.village(c);
        if (!v || !v->exists || v->places.size() < 3 || glm::distance(glm::vec2(v->center.x, v->center.z), here) > NEAR) continue;
        Crowd& crowd = crowds[{c.x, c.y}];
        crowd.center = {v->center.x, v->center.z};
        crowd.places = v->places;
        crowd.pending = std::async(std::launch::async, [village = *v, water = waterHeight, blocked = world.isBlocked]{
            return std::shared_ptr<const Footpaths>(std::make_shared<Footpaths>(village, water, blocked));
        });
    }
    for (auto& [key, crowd] : crowds){
        if (crowd.pending.valid()){
            if (crowd.pending.wait_for(std::chrono::seconds(0)) != std::future_status::ready) continue;
            crowd.paths = crowd.pending.get();
            // nobody goes where no way goes
            std::vector<Village::Place> good;
            for (const Village::Place& p : crowd.places)
                if (good.empty() || !crowd.paths->find(good[0].position, p.position).empty()) good.push_back(p);
            if (good.size() < 3 && crowd.places.size() > 3){ // the first one was the lonely one
                const Village::Place other = crowd.places[1];
                good.clear();
                for (const Village::Place& p : crowd.places) if (!crowd.paths->find(other.position, p.position).empty()) good.push_back(p);
            }
            crowd.places = good;
            if (crowd.places.size() >= 3) settle(crowd, outside);
        }
        for (Person& p : crowd.people) move(crowd, p, dt, player, outside);
    }

    // --- some wait for the train
    stationPause -= dt;
    if (stationPause <= 0.0f && world.stands){
        stationPause = 2.0f;
        std::vector<Stand> stands;
        world.stands(here, stands);
        if (stands.empty()) { waiting.clear(); station = glm::vec2(1e9f); }
        else if (glm::distance(station, stands[0].position) > 1.0f){
            station = stands[0].position;
            waiting.clear();
            for (const Stand& s : stands){
                if (random(0.0f, 1.0f) < 0.35f) continue;
                waiting.push_back(create((Kind)(int)random(0.0f, KINDS - 0.01f)));
                Person& p = waiting.back();
                p.waits = true;
                p.body.position = {s.position.x, world.ground(s.position), s.position.y};
                p.body.heading = p.faces = s.heading + random(-0.5f, 0.5f);
                p.left = 1e9f;
                p.pose.place(p.body, world.ground);
            }
        }
    }
    static Crowd nobody;
    for (Person& p : waiting){
        if (p.rank > outside){ if (glm::distance(p.body.position, camera) > 60.0f) p.doing = INSIDE; }
        else if (p.doing == INSIDE && glm::distance(p.body.position, camera) > 60.0f) p.doing = STANDING;
        if (!p.isVisible()) continue;
        notice(nobody, p, dt, player);
        p.dodging = 0.0f;
        step(p, dt, player);
    }
}

// ------------------------------------------------------------------------- for the others

bool People::busy() const{
    for (const auto& [key, crowd] : crowds) if (crowd.pending.valid()) return true;
    return false;
}

void People::forEach(const std::function<void(const Person&)>& f) const{
    for (const auto& [key, crowd] : crowds) for (const Person& p : crowd.people) if (p.isVisible()) f(p);
    for (const Person& p : waiting) if (p.isVisible()) f(p);
}

int People::count() const{
    int n = 0;
    forEach([&n](const Person&){ ++n; });
    return n;
}

void People::findObstacles(glm::vec2 p, float within, std::vector<Boat::Obstacle>& obstacles) const{
    forEach([&](const Person& person){
        const glm::vec2 at = person.at();
        if (glm::distance(at, p) < within) obstacles.push_back({at, at, 0.20f});
    });
}

bool People::stepped(Step& step){
    if (steps.empty()) return false;
    step = steps.back();
    steps.pop_back();
    return true;
}

bool People::isAnybody(glm::vec3 center, float radius) const{
    bool found = false;
    forEach([&](const Person& p){ found |= glm::distance(p.body.position, center) < radius; });
    return found;
}

// ------------------------------------------------------------------------- drawing

void People::draw(Shader& shader, const glm::mat4& viewProj, glm::vec3 camera, bool reflected, const std::function<void(const Person&)>& light){
    forEach([&](const Person& p){
        const float distance = glm::distance(p.body.position, camera);
        if (distance > (reflected ? 60.0f : SEEN)) return;
        const glm::vec4 q = viewProj * glm::vec4(p.body.position + glm::vec3(0.0f, 0.9f, 0.0f), 1.0f);
        if (q.w < -1.2f || std::fabs(q.x) > q.w + 2.4f || std::fabs(q.y) > q.w + 2.4f) return;
        std::unique_ptr<HorseModel>& model = models[p.kind];
        if (!model) model = std::make_unique<HorseModel>(directory, *data[p.kind], std::vector<std::string>{std::string(NAMES[p.kind]) + ".jpg", std::string(NAMES[p.kind]) + "_hair.jpg"}, std::vector<std::string>{});
        light(p);
        shader.setVec3("topColor", p.top);
        shader.setVec3("lowColor", p.low);
        model->draw(shader, GauchoPose::getModel(p.body), p.pose.getMatrices(), glm::vec3(0.0f), !reflected && distance < DETAILED ? HorseModel::FIRST : HorseModel::SECOND);
    });
}

void People::drawShadows(Shader& shader, glm::vec3 center, float radius){
    forEach([&](const Person& p){
        if (glm::distance(p.body.position, center) > radius || !models[p.kind]) return;
        models[p.kind]->draw(shader, GauchoPose::getModel(p.body), p.pose.getMatrices(), glm::vec3(0.0f), HorseModel::SECOND);
    });
}
