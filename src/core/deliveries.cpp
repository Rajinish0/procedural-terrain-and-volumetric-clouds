#include "deliveries.h"
#include <algorithm>
#include <cmath>

glm::vec3 Deliveries::deckPlace(int slot){
    const glm::vec3 places[PLACES] = {{-0.03f, 0.79f, 1.60f}, {-0.03f, 0.79f, 2.24f}, {-0.03f, 1.39f, 1.92f}};
    return places[slot];
}

// two next to each other and one on top
glm::vec3 Deliveries::pierPlace(const Pier& pier, int slot, float fromEnd){
    const glm::vec2 side(-pier.out.y, pier.out.x);
    const float across[] = {-0.33f, 0.33f, 0.02f};
    const glm::vec2 p = glm::vec2(pier.end.x, pier.end.z) - pier.out * fromEnd + side * across[slot];
    return {p.x, pier.end.y + HALF * (slot == 2 ? 3.0f : 1.0f), p.y};
}

const Deliveries::Pier* Deliveries::nearest(const std::vector<Pier>& piers, glm::vec2 p, float within, const glm::vec2* village){
    const Pier* best = nullptr;
    for (const Pier& pier : piers){
        if (village && glm::distance(pier.village, *village) > 1.0f) continue;
        const glm::vec2 end(pier.end.x, pier.end.z);
        // the boat can lie next to the pier too
        const float along = glm::clamp(glm::dot(end - p, pier.out), 0.0f, pier.length * 0.7f);
        const float distance = glm::distance(end - pier.out * along, p);
        if (distance < within){ within = distance; best = &pier; }
    }
    return best;
}

int Deliveries::getCargo() const{
    return (int)std::count_if(slots, slots + PLACES, [](Slot s){ return s != EMPTY; });
}

Deliveries::Result Deliveries::update(float dt, const Boat& boat, const std::vector<Pier>& piers, bool hasTarget, glm::vec2 target, bool space){
    Result result;
    const bool pressed = space && !spaceDown;
    spaceDown = space;

    // --- packages in the air
    for (Flight& f : flights) f.time += dt / 0.65f;
    for (size_t i = 0; i < flights.size();){
        const Flight& f = flights[i];
        if (f.time < 1.0f){ ++i; continue; }
        if (f.toDeck) slots[f.slot] = FULL;
        else left.push_back({f.to, 0.0f});
        ++result.knocks;
        flights.erase(flights.begin() + i);
    }
    for (Left& l : left) l.age += dt;
    left.erase(std::remove_if(left.begin(), left.end(), [](const Left& l){ return l.age > 40.0f; }), left.end());

    if (unloading && flights.empty()){
        unloading = false;
        result.event = DELIVERED;
        result.position = unloadedAt;
        result.village = unloadedVillage;
        return result;
    }

    // --- at a pier
    const glm::vec2 p(boat.getPos().x, boat.getPos().z);
    const float speed = glm::length(boat.getVelocity());
    const Pier* pier = nearest(piers, p, REACH);
    if (!pier || speed > SLOW) waited = std::min(waited, 0.0f);
    waited += dt;
    const bool ready = pier && flights.empty() && ((speed < SLOW && waited > 0.7f) || (pressed && speed < 5.0f));
    if (ready){
        const bool here = hasTarget && glm::distance(pier->village, target) < 1.0f;
        const int cargo = getCargo();
        if (cargo && here){
            int order = 0;
            for (int i = PLACES - 1; i >= 0; --i){ // the one on top first
                if (slots[i] != FULL) continue;
                slots[i] = EMPTY;
                flights.push_back({deckPlace(i), pierPlace(*pier, order, 3.4f), true, false, i, -0.45f * order});
                ++order;
            }
            unloading = true;
            unloadedAt = pier->end;
            unloadedVillage = pier->village;
            waited = -2.0f;
            return result;
        }
        if (!cargo){
            for (int i = 0; i < PLACES; ++i){
                slots[i] = COMING;
                flights.push_back({pierPlace(*pier, 2 - i, 1.0f), deckPlace(i), false, true, i, -0.45f * i});
            }
            waited = -2.0f;
            result.event = LOADED;
            result.position = pier->end;
            result.village = pier->village;
            return result;
        }
    }

    return result;
}

void Deliveries::place(const Boat& boat, const std::vector<Pier>& piers, bool sailing, std::vector<glm::mat4>& crates) const{
    const glm::mat4 deck = boat.getMatrix();
    auto at = [](glm::vec3 p, float turn){ return glm::rotate(glm::translate(glm::mat4(1.0f), p), turn, glm::vec3(0.0f, 1.0f, 0.0f)); };
    if (boat.isPlaced()){
        for (int i = 0; i < PLACES; ++i)
            if (slots[i] == FULL) crates.push_back(deck * at(deckPlace(i), 0.08f * (i - 1)));
    }
    for (const Flight& f : flights){
        const float t = glm::clamp(f.time, 0.0f, 1.0f);
        const glm::vec3 from = f.fromDeck ? glm::vec3(deck * glm::vec4(f.from, 1.0f)) : f.from;
        const glm::vec3 to = f.toDeck ? glm::vec3(deck * glm::vec4(f.to, 1.0f)) : f.to;
        const glm::vec3 p = glm::mix(from, to, t) + glm::vec3(0.0f, (1.2f + 0.12f * glm::distance(from, to)) * 4.0f * t * (1.0f - t), 0.0f);
        crates.push_back(at(p, t * 1.5708f));
    }
    for (const Left& l : left){
        const float size = glm::smoothstep(40.0f, 38.5f, l.age);
        crates.push_back(glm::scale(at(l.position, l.position.x), glm::vec3(size)));
    }
    if (!sailing || getCargo() || unloading) return;
    for (const Pier& pier : piers){
        if (glm::distance(pier.end, boat.getPos()) > 250.0f) continue; // too small to be seen
        for (int i = 0; i < PLACES; ++i)
            crates.push_back(at(pierPlace(pier, i, 1.0f), std::atan2(pier.out.x, pier.out.y) + 0.07f * (i - 1)));
    }
}
