#ifndef DELIVERIES_H
#define DELIVERIES_H

#include <glm/glm.hpp>
#include <vector>
#include "boat.h"

/*
The packages of the boat: it loads them at a pier by lying still there, and unloads them at a pier
of the village they are for. The airplane has its own packages, see Airplane.
*/
class Deliveries{
public:
    static constexpr int PLACES = 3;        // for packages on the deck
    static constexpr float HALF = 0.3f;     // half the size of a package
    static constexpr float REACH = 7.5f;    // from the middle of the boat to the pier
    static constexpr float SLOW = 1.5f;     // speed at which it counts as lying still

    struct Pier{
        glm::vec3 end;       // of the planks, on top
        glm::vec2 out;       // direction away from the land
        float length;
        glm::vec2 village;   // its center
    };

    enum Event {NOTHING, LOADED, DELIVERED};
    struct Result{
        Event event = NOTHING;
        glm::vec3 position = glm::vec3(0.0f); // of the pier
        glm::vec2 village = glm::vec2(0.0f);
        int knocks = 0; // packages that were put down in this moment
    };

    // target is the center of the village where the packages have to go. Space doesn't wait until the boat lies still
    Result update(float dt, const Boat& boat, const std::vector<Pier>& piers, bool hasTarget, glm::vec2 target, bool space);

    int getCargo() const;  // on the deck or on the way there
    bool isBusy() const { return !flights.empty(); }

    // where to draw the crates. Packages wait at all the piers as long as the boat is empty
    void place(const Boat& boat, const std::vector<Pier>& piers, bool sailing, std::vector<glm::mat4>& crates) const;

    // nullptr if there is none within that distance
    static const Pier* nearest(const std::vector<Pier>& piers, glm::vec2 p, float within, const glm::vec2* village = nullptr);

private:
    struct Flight{
        glm::vec3 from, to; // on the deck in the space of the boat, otherwise in the world
        bool fromDeck, toDeck;
        int slot;
        float time; // negative: waits. 0..1 in the air
    };
    enum Slot {EMPTY, COMING, FULL};

    static glm::vec3 deckPlace(int slot);
    static glm::vec3 pierPlace(const Pier& pier, int slot, float fromEnd);

    Slot slots[PLACES] = {};
    std::vector<Flight> flights;
    struct Left{ glm::vec3 position; float age; };
    std::vector<Left> left; // delivered packages, until somebody takes them away
    float waited = 0.0f;    // how long it has been lying at the pier
    bool unloading = false, spaceDown = false;
    glm::vec3 unloadedAt = glm::vec3(0.0f);
    glm::vec2 unloadedVillage = glm::vec2(0.0f);
};

#endif
