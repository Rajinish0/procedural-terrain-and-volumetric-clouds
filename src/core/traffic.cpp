#include "traffic.h"
#include "engine_consts.h"
#include "waves.h"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <string>

namespace {
    // speed, how fast it turns, how fast it moves on the waves, tone of the horn (0: none)
    struct Manner{ float cruise, agile, waves, horn; };
    const Manner MANNERS[Traffic::KINDS] = {{5.5f, 0.34f, 4.0f, 1.75f}, {7.5f, 0.20f, 1.5f, 1.0f}, {5.0f, 0.17f, 1.2f, 0.72f}, {4.6f, 0.34f, 3.0f, 0.0f}};
    const glm::vec2 WIND = glm::normalize(glm::vec2(1.1f, -0.8f)); // like the rain
}

const ShipModels::Shape& Traffic::shapeOf(Kind kind){
    static const ShipModels::Shape fishing = {Boat::LENGTH, Boat::WIDTH, glm::vec3(0.0f), glm::vec3(0.0f), glm::vec3(0.0f)};
    return kind == FERRY ? ShipModels::FERRY : kind == FREIGHTER ? ShipModels::FREIGHTER : kind == SAILBOAT ? ShipModels::SAILBOAT : fishing;
}

Traffic::Traffic(float waterHeight, std::function<float(glm::vec2)> depth, unsigned int seed)
    :waterHeight(waterHeight), depth(depth), generator(seed), route(depth, 1.7f) {}

void Traffic::update(float dt, float time, float waves, glm::vec2 player, const Boat* boat, const std::vector<Deliveries::Pier>& piers){
    dt = glm::clamp(dt, 0.0f, 0.1f);
    age += dt;
    if (!enabled){
        ships.clear();
        searching = false;
        age = 0.0f;
        return;
    }
    for (size_t i = 0; i < ships.size();){
        if (glm::distance(ships[i].position, player) < GONE){ ++i; continue; }
        ships.erase(ships.begin() + i);
        searching = false; // the numbers of the ships have changed
    }
    search(player, piers);

    for (Ship& s : ships) sail(s, dt, boat);
    keepApart(dt);
    for (Ship& s : ships){
        // floats on the waves, a large one hardly notices the small ones
        const glm::vec2 bow = s.bow(), right(-bow.y, bow.x);
        const float l = s.length() * 0.37f, w = s.width() * 0.37f, smooth = 1.0f - std::exp(-MANNERS[s.kind].waves * dt), heel = s.kind == SAILBOAT ? 0.20f * glm::dot(right, WIND) : 0.0f;
        auto wave = [&](glm::vec2 offset){ return Waves::height(s.position + offset, time, waves); };
        const float front = wave(bow * l), back = wave(bow * -l), starboard = wave(right * w), port = wave(-right * w);
        s.lift  += (0.25f * (front + back + starboard + port) - s.lift) * smooth;
        s.pitch += ((front - back) / (2.0f * l) + 0.003f * s.speed - s.pitch) * smooth;
        s.roll  += ((port - starboard) / (2.0f * w) * 0.7f + 0.03f * s.turn * s.speed + heel - s.roll) * smooth;
    }
}

// for a ship that waits, or for a new one
void Traffic::search(glm::vec2 player, const std::vector<Deliveries::Pier>& piers){
    if (searching){
        route.sail(from, to, age < 5.0f ? 700 : 120); // the first ones are needed soon
        if (route.isSearching()) return;
        searching = false;
        if (route.hasFailed() || route.getPoints().size() < 2) return;
        if (searchingFor < 0){ launch(player); return; }
        Ship& s = ships[searchingFor];
        s.way = route.getPoints();
        s.next = 1;
        s.village = toVillage;
        return;
    }
    if ((pause -= 1.0f / 60.0f) > 0.0f || piers.size() < 2) return;
    pause = age < 5.0f ? 0.0f : 0.3f;

    searchingFor = -1;
    glm::vec2 village(1e9f);
    for (size_t i = 0; i < ships.size(); ++i)
        if (ships[i].way.empty() && ships[i].waiting <= 0.0f){
            searchingFor = (int)i;
            from = ships[i].position;
            village = ships[i].village;
        }
    // rather one near the player, there they are seen
    auto any = [&]() -> const Deliveries::Pier& {
        const Deliveries::Pier* best = nullptr;
        for (int i = 0; i < 3; ++i){
            const Deliveries::Pier& p = piers[generator() % piers.size()];
            if (!best || glm::distance(p.village, player) < glm::distance(best->village, player)) best = &p;
        }
        return *best;
    };
    auto berth = [](const Deliveries::Pier& p){ return glm::vec2(p.end.x, p.end.z) + p.out * BERTH; };
    if (searchingFor < 0){
        if ((int)ships.size() >= SHIPS) return;
        const Deliveries::Pier& p = any();
        from = berth(p);
        village = p.village;
    }
    const Deliveries::Pier& p = any();
    const float distance = glm::distance(berth(p), from);
    if (glm::distance(p.village, village) < 1.0f || distance < 120.0f || distance > 800.0f) return;
    // two at the same pier would be in each other's way
    for (const Ship& s : ships)
        if (glm::distance(s.way.empty() ? s.position : s.way.back(), berth(p)) < 30.0f) return;
    to = berth(p);
    toVillage = p.village;
    searching = true;
}

void Traffic::launch(glm::vec2 player){
    // somewhere on its way, but nobody should see how it appears. At the beginning nobody looks yet
    const std::vector<glm::vec2>& points = route.getPoints();
    const bool start = age < 5.0f;
    auto hidden = [&](glm::vec2 p){ // behind a hill
        for (float t = 0.1f; t < 0.95f; t += 0.05f) if (depth(glm::mix(player, p, t)) < -12.0f) return true;
        return false;
    };
    std::vector<std::pair<glm::vec2, size_t>> good;
    for (size_t i = 0; i + 1 < points.size(); ++i){
        const float length = glm::distance(points[i], points[i + 1]);
        for (float t = 0.0f; t < length; t += 20.0f){
            const glm::vec2 p = glm::mix(points[i], points[i + 1], t / length);
            const float d = glm::distance(p, player);
            const glm::vec2 along = (points[i + 1] - points[i]) / std::max(length, 0.01f);
            bool isFree = d < GONE - 80.0f && d > (start ? 75.0f : 180.0f) && (start || d > 450.0f || hidden(p));
            for (float at = -10.0f; at < 21.0f; at += 5.0f) isFree = isFree && depth(p + along * at) > 2.5f;
            for (const Ship& s : ships) isFree = isFree && glm::distance(s.position, p) > 60.0f;
            if (isFree) good.push_back({p, i + 1});
        }
    }
    if (good.empty()) return;

    const glm::vec3 white(0.60f, 0.60f, 0.57f), looks[][2] = {
        {{0.045f, 0.13f, 0.24f}, white * 0.9f},              {{0.30f, 0.035f, 0.025f}, white * 0.9f},
        {{0.05f, 0.17f, 0.11f}, {0.55f, 0.33f, 0.05f}},      {white, {0.05f, 0.16f, 0.30f}},
        {{0.58f, 0.34f, 0.06f}, {0.20f, 0.05f, 0.03f}},      {{0.10f, 0.11f, 0.12f}, {0.42f, 0.10f, 0.03f}}};
    Ship s;
    s.kind = missing();
    const auto& look = looks[generator() % 6];
    s.hull = look[0];
    s.trim = look[1];
    if (s.kind == FERRY){ s.hull = white; s.trim = {0.05f, 0.15f, 0.30f}; }
    if (s.kind == FREIGHTER){ s.hull = generator() % 2 ? glm::vec3(0.05f, 0.10f, 0.09f) : glm::vec3(0.24f, 0.035f, 0.025f); s.trim = {0.50f, 0.25f, 0.03f}; }
    if (s.kind == SAILBOAT){ s.hull = generator() % 2 ? white : glm::vec3(0.035f, 0.075f, 0.13f); s.trim = {0.20f, 0.095f, 0.038f}; }
    // the first ones are near enough to be seen
    if (start) std::sort(good.begin(), good.end(), [&](const auto& a, const auto& b){ return glm::distance(a.first, player) < glm::distance(b.first, player); });
    const auto& [p, next] = good[generator() % (start ? std::min<size_t>(good.size(), 4) : good.size())];
    s.position = p;
    s.way = points;
    s.next = next;
    const glm::vec2 d = points[next] - p;
    s.heading = std::atan2(d.x, -d.y);
    s.speed = 3.0f;
    s.village = toVillage;
    ships.push_back(s);
}

// the next kind, so that there is always something of everything
Traffic::Kind Traffic::missing() const{
    int count[KINDS] = {};
    for (const Ship& s : ships) ++count[s.kind];
    for (Kind k : {FERRY, SAILBOAT, FREIGHTER, FISHING, SAILBOAT, FISHING})
        if (--count[k] < 0) return k;
    return FISHING;
}

// blows the horn when the player bumps into it, once until they have been apart for a while
void Traffic::complain(Ship& s, float dt, const Boat& boat){
    const glm::vec3 d = boat.getDirection();
    const glm::vec2 player(boat.getPos().x, boat.getPos().z), bow(d.x, d.z), half = s.bow() * 0.5f * (s.length() - s.width());
    bool touching = false;
    for (float along : {-2.8f, -1.4f, 0.0f, 1.4f, 2.8f}){
        const glm::vec2 p = player + bow * along - s.position;
        const glm::vec2 nearest = half * glm::clamp(glm::dot(p, half) / glm::dot(half, half), -1.0f, 1.0f);
        // a bit more than the distance at which Boat::collide stops it
        touching = touching || glm::distance(p, nearest) < 0.5f * s.width() + (std::fabs(along) > 2.0f ? 0.7f : 1.2f) + 0.15f;
    }
    if (!touching){ s.apart += dt; return; }
    if (s.apart > 4.0f && MANNERS[s.kind].horn > 0.0f)
        horns.push_back({{s.position.x, waterHeight + 4.0f, s.position.y}, MANNERS[s.kind].horn});
    s.apart = 0.0f;
}

void Traffic::sail(Ship& s, float dt, const Boat* boat){
    if (boat && boat->isPlaced()) complain(s, dt, *boat);
    const glm::vec2 bow = s.bow(), right(-bow.y, bow.x);
    const float cruise = MANNERS[s.kind].cruise;
    float wanted = 0.0f, steer = 0.0f;

    if (s.way.empty()) s.waiting -= dt;
    else {
        while (s.next + 1 < s.way.size() && glm::distance(s.position, s.way[s.next]) < 11.0f) ++s.next;
        // towards a point a bit further along the way
        const glm::vec2 a = s.way[s.next - 1], b = s.way[s.next], line = b - a;
        const float length = std::max(glm::length(line), 0.01f);
        const float along = glm::clamp(glm::dot(s.position - a, line) / length + s.length() * 0.8f + 6.0f, 0.0f, length);
        const glm::vec2 aim = a + line / length * along - s.position;
        const float rest = s.next + 1 == s.way.size() ? glm::distance(s.position, b) : 1e9f;
        const float error = std::atan2(glm::dot(aim, right), glm::dot(aim, bow));
        steer = glm::clamp(error * 1.2f, -1.0f, 1.0f);
        wanted = std::min(cruise, 0.6f + 0.22f * rest) * glm::mix(1.0f, 0.45f, glm::smoothstep(0.3f, 1.3f, std::fabs(error)));
        if (rest < 5.0f){
            s.way.clear();
            s.waiting = random(10.0f, 26.0f);
        }

        // --- somebody in front of it? Both go to the right
        auto avoid = [&](glm::vec2 p, glm::vec2 velocity, float size){
            const glm::vec2 to = p - s.position;
            const float ahead = glm::dot(to, bow), side = glm::dot(to, right), reach = 0.5f * (s.length() + size);
            const float width = 0.5f * s.width() + 4.0f;
            if (std::fabs(ahead) < reach + 2.0f && std::fabs(side) < width + 4.0f){ // next to each other
                steer = glm::clamp(steer - (side > 0.0f ? 1.0f : -1.0f), -1.0f, 1.0f);
                if (ahead > 0.0f) wanted = std::min(wanted, std::fabs(side) < width ? -1.2f : 2.0f);
                return;
            }
            if (ahead < 0.0f || ahead > reach + 32.0f || std::fabs(side) > width + 0.2f * ahead) return;
            if (glm::dot(velocity, bow) > s.speed + 0.5f) return; // faster in the same direction
            const float near = glm::smoothstep(reach + 32.0f, reach + 6.0f, ahead);
            steer = glm::clamp(steer + (side > 3.0f ? -1.0f : 1.0f) * near * 1.6f, -1.0f, 1.0f);
            wanted *= glm::mix(1.0f, 0.35f, near);
            if (ahead < reach + 5.0f && std::fabs(side) < width - 1.0f) wanted = -1.2f; // back, for more room to turn
        };
        // --- does somebody cross its way? The one that comes later in the list waits
        auto giveWay = [&](glm::vec2 p, glm::vec2 velocity, float size){
            const glm::vec2 to = p - s.position, v = velocity - bow * std::max(s.speed, 1.0f);
            const float when = glm::clamp(-glm::dot(to, v) / std::max(glm::dot(v, v), 0.01f), 0.0f, 12.0f);
            const float miss = glm::length(to + v * when), safe = 0.5f * (s.length() + size) + 3.0f;
            if (when <= 0.0f || miss > safe || glm::dot(to, bow) < 0.0f) return;
            wanted *= glm::mix(0.0f, 1.0f, glm::smoothstep(4.0f, 12.0f, when));
        };
        if (boat && boat->isPlaced()) avoid({boat->getPos().x, boat->getPos().z}, boat->getVelocity(), Boat::LENGTH);
        for (const Ship& o : ships)
            if (&o != &s && glm::distance(o.position, s.position) < 150.0f){
                avoid(o.position, o.bow() * o.speed, o.length());
                if (&o < &s && o.speed > 0.5f && std::fabs(glm::dot(o.bow(), bow)) < 0.8f) giveWay(o.position, o.bow() * o.speed, o.length());
            }

        // --- and not onto the shore, whatever the reason was to go there
        auto shallow = [&](float ahead, float side){
            const float d = depth(s.position + bow * (0.5f * s.length() + ahead) + right * side);
            return glm::smoothstep(2.6f, 1.4f, d);
        };
        const float look = 5.0f + 1.3f * std::max(s.speed, 0.0f), wide = s.width() * 0.5f + 0.3f * look;
        const float starboard = shallow(look, wide), port = shallow(look, -wide), front = shallow(look * 0.6f, 0.0f);
        if (std::max(starboard, port) > 0.0f) steer = glm::clamp(steer + (port - starboard) * 1.6f, -1.0f, 1.0f);
        wanted *= 1.0f - 0.6f * std::max(front, std::min(starboard, port));
        for (float ahead = 2.0f; ahead < 17.0f; ahead += 2.5f) // it has to be able to stop
            if (shallow(ahead, 0.0f) > 0.3f){ wanted = std::min(wanted, std::sqrt(2.0f * 1.5f * (ahead - 2.0f)) + 0.3f); break; }
        if (std::max(shallow(1.0f, 0.0f), std::max(shallow(0.0f, s.width() * 0.5f), shallow(0.0f, -s.width() * 0.5f))) > 0.6f) wanted = -1.2f;
        if (wanted < 0.0f && shallow(-s.length() - 1.5f, 0.0f) > 0.6f) wanted = 0.0f;
    }

    // somewhere else then
    s.stuck = !s.way.empty() && s.speed < 0.3f ? s.stuck + dt : 0.0f;
    if (s.stuck > 12.0f){
        s.way.clear();
        s.waiting = s.stuck = 0.0f;
    }

    s.speed += glm::clamp(wanted - s.speed, -2.2f * dt, 0.7f * dt);
    const float agile = MANNERS[s.kind].agile * std::max(glm::smoothstep(0.0f, 2.5f, s.speed), s.way.empty() ? 0.0f : 0.35f);
    s.turn += (steer * agile - s.turn) * (1.0f - std::exp(-1.5f * dt));
    s.heading = std::remainder(s.heading + s.turn * dt, glm::two_pi<float>());
    s.position += s.bow() * s.speed * dt;
}

// they fend each other off before they touch
void Traffic::keepApart(float dt){
    const float ROOM = 2.5f;
    for (size_t i = 0; i < ships.size(); ++i)
        for (size_t k = 0; k < i; ++k){
            Ship &a = ships[i], &b = ships[k];
            if (glm::distance(a.position, b.position) > 0.5f * (a.length() + b.length()) + ROOM) continue;
            glm::vec2 apart(0.0f);
            float closest = 1e9f;
            for (float at : {-0.4f, -0.2f, 0.0f, 0.2f, 0.4f})
                for (float to : {-0.4f, -0.2f, 0.0f, 0.2f, 0.4f}){
                    const glm::vec2 d = a.position + a.bow() * at * a.length() - b.position - b.bow() * to * b.length();
                    if (glm::length(d) < closest){ closest = glm::length(d); apart = d / std::max(closest, 0.01f); }
                }
            const float missing = ROOM - (closest - 0.5f * (a.width() + b.width()));
            if (missing <= 0.0f) continue;
            auto push = [&](Ship& s, glm::vec2 way){
                const glm::vec2 p = s.position + way * std::min(missing * 2.0f, 4.0f) * dt;
                if (depth(p + s.bow() * 0.5f * s.length()) > 1.5f && depth(p - s.bow() * 0.5f * s.length()) > 1.5f) s.position = p;
            };
            push(a, apart);
            push(b, -apart);
        }
}

void Traffic::addObstacles(glm::vec2 p, std::vector<Boat::Obstacle>& obstacles) const{
    for (const Ship& s : ships){
        if (glm::distance(s.position, p) > 40.0f) continue;
        const float half = 0.5f * (s.length() - s.width());
        obstacles.push_back({s.position - s.bow() * half, s.position + s.bow() * half, s.width() * 0.5f});
    }
}

bool Traffic::hear(Horn& horn){
    if (horns.empty()) return false;
    horn = horns.back();
    horns.pop_back();
    return true;
}

glm::mat4 Traffic::matrixOf(const Ship& s) const{
    glm::mat4 m = glm::translate(glm::mat4(1.0f), {s.position.x, waterHeight + s.lift, s.position.y});
    m = glm::rotate(m, -s.heading, Y_AXIS);
    m = glm::rotate(m, s.pitch, X_AXIS);
    return glm::rotate(m, -s.roll, Z_AXIS);
}

void Traffic::draw(Shader& shader, Boat& model, glm::vec3 camera, float distance, const std::function<float(glm::vec3)>& sunlit){
    for (const Ship& s : ships){
        const glm::vec3 p(s.position.x, waterHeight, s.position.y);
        if (glm::distance(p, camera) > distance) continue;
        shader.setFloat("sunlit", sunlit(p));
        if (s.kind == FISHING){
            model.drawAt(shader, matrixOf(s), 0.3f + 0.05f * s.speed, s.hull, s.trim);
            continue;
        }
        ShapeMesh& mesh = models[s.kind];
        if (!mesh.isReady()){
            if (s.kind == FERRY) ShipModels::buildFerry(mesh);
            else if (s.kind == FREIGHTER) ShipModels::buildFreighter(mesh);
            else ShipModels::buildSailboat(mesh);
            mesh.upload();
        }
        const ShipModels::Shape& shape = shapeOf(s.kind);
        shader.setMatrix("model", matrixOf(s));
        shader.setFloat("wind", 0.4f + 0.05f * s.speed);
        shader.setVec3("hullColor", s.hull);
        shader.setVec3("trimColor", s.trim);
        shader.setVec3("houseMin", shape.houseMin);
        shader.setVec3("houseMax", shape.houseMax);
        shader.setVec3("lantern", shape.lantern);
        mesh.draw();
    }
}

void Traffic::apply(Shader& shader) const{
    for (int i = 0; i < SHIPS; ++i){
        const std::string index = "[" + std::to_string(i) + "]";
        const bool exists = i < (int)ships.size();
        shader.setVec4("ships" + index, exists ? glm::vec4(ships[i].position, ships[i].bow()) : glm::vec4(0.0f));
        shader.setVec4("shipSizes" + index, exists ? glm::vec4(ships[i].length() * 0.5f, ships[i].width() * 0.5f, ships[i].speed, 0.0f) : glm::vec4(0.0f));
    }
}
