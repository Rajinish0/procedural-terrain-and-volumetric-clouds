#ifndef CIRCUIT_H
#define CIRCUIT_H

#include <glm/glm.hpp>
#include <memory>
#include <vector>
#include "track.h"

/*
The race tracks. The world is divided into regions of 4 x 4 village cells, and each one has a closed dirt
track if there is enough gentle land for it. It avoids the water, cliffs,
houses and the railway. It only depends on the region. No OpenGL needed.
*/
struct Circuit{
    static constexpr int   CELLS = 4;
    static constexpr float REGION = CELLS * Village::CELL;
    static constexpr glm::vec2 SHIFT = glm::vec2(2.0f, 3.0f); // cells, so that the start of the game is in the middle of one
    static constexpr float HALF = 4.2f;      // half of its width
    static constexpr float STEP = 2.0f;      // between two points
    static constexpr float TIGHTEST = 11.0f; // radius that the curves are smoothed to
    static constexpr float HAIRPIN = 6.0f;   // but some corners stay sharper, never more than this
    static constexpr float SHORTEST = 480.0f, LONGEST = 1250.0f;

    struct Point{
        glm::vec3 position; // on the ground
        glm::vec2 along;    // direction of the race
        float curve;        // 1 / radius, to the right
    };
    std::vector<Point> points; // closed: behind the last one comes the first one, which is the starting line. Empty: there is none
    float length = 0.0f;
    glm::vec2 lo = glm::vec2(1e9f), hi = glm::vec2(-1e9f);

    bool exists() const { return !points.empty(); }
    static Circuit build(glm::ivec2 region, float waterHeight);
    // The same, but every one is only built once. Can be called from every thread, and waits until it is there
    static std::shared_ptr<const Circuit> get(glm::ivec2 region, float waterHeight);
    static glm::ivec2 regionOf(glm::vec2 p);
    static glm::ivec2 firstCell(glm::ivec2 region); // the one in the north west
    // the one of that village cell, if it comes closer than that to the cell. Otherwise nullptr
    static std::shared_ptr<const Circuit> around(glm::ivec2 cell, float margin, float waterHeight);

    // that many m behind the starting line
    Point at(float distance) const;
    // How far it is to the middle of the track, 1e9f when it is more than reach. along: from the starting line,
    // aside: to the right
    float distanceTo(glm::vec2 p, float reach = 40.0f, float* along = nullptr, float* aside = nullptr) const;
};

#endif
