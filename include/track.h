#ifndef TRACK_H
#define TRACK_H

#include <glm/glm.hpp>
#include <memory>
#include <vector>
#include "villages.h"

/*
The railway through the islands. In every third row of village cells there is a line that goes on for
ever from west to east. In each of these cells it has a stop: at the village, or just somewhere on low
ground when there is none. A stretch is the way from one stop to the next one. It looks for flat land,
goes around the houses, over the water on bridges and through the mountains in tunnels.
Everything only depends on the cells. No OpenGL needed.
*/
struct Stop{
    static constexpr float LENGTH = 52.0f; // straight and level

    glm::vec3 position = glm::vec3(0.0f); // of the rails in the middle
    glm::vec2 along = glm::vec2(1.0f, 0.0f);
    bool station = false;
    float side = 1.0f;                    // of the platform, 1 is on the right when looking to the east
};

struct Stretch{
    static constexpr int   ROWS = 3;        // every third row has a line
    static constexpr float STEP = 2.0f;     // between two points
    static constexpr float STEEPEST = 0.06f;
    static constexpr float TIGHTEST = 28.0f; // radius of a curve
    static constexpr float BED = 0.45f;     // the rails are that far above the ground
    static constexpr float ROOF = 5.2f;     // height of a tunnel above the rails

    enum Kind : unsigned char {GROUND, VIADUCT, BRIDGE, TUNNEL}; // bridge: over water
    struct Point{
        glm::vec3 position; // between the rails, on their upper side
        glm::vec2 along;    // direction, to the east
        float ground;       // highest ground below the track
        Kind kind;
    };

    Stop from, to;
    std::vector<Point> points; // from the middle of one stop to the middle of the next one, equally spaced
    float length = 0.0f;
    glm::vec2 lo = glm::vec2(1e9f), hi = glm::vec2(-1e9f); // around all of it

    static bool isLine(int row){ return ((row % ROWS) + ROWS) % ROWS == 0; }
    // the village of a cell without the light on the ground, that takes the longest. Every one is only planned once
    static std::shared_ptr<const Village> planOf(glm::ivec2 cell, float waterHeight);
    static Stop findStop(glm::ivec2 cell, float waterHeight);
    // From the stop of that cell to the one east of it. The row has to have a line
    static Stretch build(glm::ivec2 cell, float waterHeight);

    // The same, but every one is only built once. Can be called from every thread, and waits until it is there
    static std::shared_ptr<const Stretch> get(glm::ivec2 cell, float waterHeight);
    // all that come closer than that to a village cell
    static std::vector<std::shared_ptr<const Stretch>> around(glm::ivec2 cell, float margin, float waterHeight);

    // is there something to see of it from above? A tunnel has a roof of stone where it isn't deep enough
    static bool isOpen(const Point& p) { return p.kind != TUNNEL || p.ground < p.position.y + 8.0f; }

    // at that many units behind the first point
    Point at(float distance) const;

    // How far it is to the middle of the track, where it isn't deep below the ground. 1e9f when it is far away.
    // above: height of the rails over the ground there
    float distanceTo(glm::vec2 p, float* above = nullptr) const;
    // to the platforms with their ramps and the way to them, on the ground
    float distanceToStation(glm::vec2 p) const;
};

#endif
