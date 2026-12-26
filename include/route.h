#ifndef ROUTE_H
#define ROUTE_H

#include <glm/glm.hpp>
#include <cstdint>
#include <functional>
#include <queue>
#include <unordered_map>
#include <vector>

/*
The way to the target: straight for the airplane, over deep water for the boat.
The search (A*) is spread over several frames.
*/
class Route{
public:
    static constexpr float CELL = 8.0f;       // of the grid that is searched
    static constexpr float ASTRAY = 30.0f;    // further away from the route a new one is searched
    static constexpr int   LIMIT = 12000;     // cells, then it gives up

    // depth of the water, negative on land
    Route(std::function<float(glm::vec2)> depth, float neededDepth)
        :depth(std::move(depth)), neededDepth(neededDepth){}

    // call one of them in each frame
    void fly(glm::vec2 from, glm::vec2 to);
    void sail(glm::vec2 from, glm::vec2 to, int cells = 120);

    bool isSearching() const { return searching; }
    bool hasFailed() const { return failed; } // the target can't be reached by boat
    const std::vector<glm::vec2>& getPoints() const { return points; }

    // Points on the way from p, in equal distances. They stay in their place while p moves
    std::vector<glm::vec2> dots(glm::vec2 p, float spacing, float radius) const;

private:
    struct Node{ float cost; glm::ivec2 parent; bool closed; };
    struct Open{ float estimate; glm::ivec2 cell; bool operator<(const Open& o) const { return estimate > o.estimate; } };

    static std::int64_t key(glm::ivec2 c){ return ((std::int64_t)c.x << 32) ^ (std::uint32_t)c.y; }
    static glm::vec2 middle(glm::ivec2 c){ return (glm::vec2(c) + 0.5f) * CELL; }
    float cellDepth(glm::ivec2 c);
    bool nearestWater(glm::vec2 p, glm::ivec2& cell);
    bool isFree(glm::vec2 a, glm::vec2 b); // for the boat, on the straight line
    size_t nextPoint(glm::vec2 p, float* distance = nullptr) const;
    void start(glm::vec2 from, glm::vec2 to);
    void finish();

    std::function<float(glm::vec2)> depth;
    float neededDepth;
    std::unordered_map<std::int64_t, float> depths; // that were already needed
    std::unordered_map<std::int64_t, Node> nodes;
    std::priority_queue<Open> open;
    glm::ivec2 first = glm::ivec2(0), last = glm::ivec2(0);
    glm::vec2 begin = glm::vec2(0.0f), target = glm::vec2(1e9f);
    std::vector<glm::vec2> points;
    int visited = 0;
    bool searching = false, failed = false;
};

#endif
