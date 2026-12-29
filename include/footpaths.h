#ifndef FOOTPATHS_H
#define FOOTPATHS_H

#include <glm/glm.hpp>
#include <cstdint>
#include <functional>
#include <vector>
#include "villages.h"

/*
Where one can walk in a village. A grid with the height of the ground and how nice it is to walk there:
people like the paths, and don't walk through houses, water, cliffs and over the rails.
Making one takes a while, so it happens in the background. No OpenGL needed.
*/
class Footpaths{
public:
    static constexpr float CELL = 1.25f;
    static constexpr int   SIZE = 124; // cells, a bit more than Village::EXTENT on every side

    // isBlocked: something that the village doesn't know
    Footpaths(const Village& village, float waterHeight, const std::function<bool(glm::vec2)>& isBlocked = {});

    // the way without its first point, empty when there is none
    std::vector<glm::vec2> find(glm::vec2 from, glm::vec2 to) const;
    bool isFree(glm::vec2 p) const;
    bool isFree(glm::vec2 a, glm::vec2 b) const; // the straight line

private:
    static constexpr std::uint8_t BLOCKED = 255;
    glm::ivec2 cellOf(glm::vec2 p) const { return glm::ivec2(glm::floor((p - corner) / CELL)); }
    glm::vec2 middle(glm::ivec2 c) const { return corner + (glm::vec2(c) + 0.5f) * CELL; }
    std::uint8_t costOf(glm::ivec2 c) const { return c.x < 0 || c.y < 0 || c.x >= SIZE || c.y >= SIZE ? BLOCKED : costs[c.y * SIZE + c.x]; }
    bool nearestFree(glm::vec2 p, glm::ivec2& cell) const;

    glm::vec2 corner;
    std::vector<std::uint8_t> costs; // 10 is a path
};

#endif
