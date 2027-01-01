#include "footpaths.h"
#include <algorithm>
#include <cmath>
#include <queue>

Footpaths::Footpaths(const Village& village, float waterHeight, const std::function<bool(glm::vec2)>& isBlocked)
    :corner(glm::vec2(village.center.x, village.center.z) - 0.5f * SIZE * CELL), costs(SIZE * SIZE, BLOCKED)
{
    std::vector<float> heights((SIZE + 1) * (SIZE + 1));
    for (int y = 0; y <= SIZE; ++y)
        for (int x = 0; x <= SIZE; ++x)
            heights[y * (SIZE + 1) + x] = Village::height(corner + glm::vec2(x, y) * CELL, 6);
    auto inHouse = [&](glm::vec2 p){
        for (int type : {Village::HOUSE, Village::TOWER, Village::LIGHTHOUSE})
            for (const Village::Building& b : village.buildings[type]){
                const glm::vec2 way = p - glm::vec2(b.position.x, b.position.z), front(std::sin(b.yaw), std::cos(b.yaw)), right(front.y, -front.x);
                if (std::fabs(glm::dot(way, right)) < 0.5f * b.size.x + 0.55f && std::fabs(glm::dot(way, front)) < 0.5f * b.size.z + 0.55f) return true;
            }
        return false;
    };
    for (int y = 0; y < SIZE; ++y)
        for (int x = 0; x < SIZE; ++x){
            auto at = [&](int i, int j){ return heights[(y + j) * (SIZE + 1) + x + i]; };
            const float lowest = std::min({at(0, 0), at(1, 0), at(0, 1), at(1, 1)}), highest = std::max({at(0, 0), at(1, 0), at(0, 1), at(1, 1)});
            const float slope = (highest - lowest) / CELL;
            const glm::vec2 p = middle({x, y});
            if (lowest < waterHeight + 0.12f || slope > 1.05f || inHouse(p) || village.toStand(p) < 0.9f || (isBlocked && isBlocked(p))) continue;
            costs[y * SIZE + x] = (std::uint8_t)(village.isPath(p) ? 10 : 19 + (int)(30.0f * std::max(slope - 0.2f, 0.0f)));
        }
}

bool Footpaths::isFree(glm::vec2 p) const{ return costOf(cellOf(p)) != BLOCKED; }

bool Footpaths::isFree(glm::vec2 a, glm::vec2 b) const{
    const int steps = std::max((int)(glm::distance(a, b) / (0.4f * CELL)), 1);
    for (int i = 0; i <= steps; ++i) if (!isFree(glm::mix(a, b, (float)i / steps))) return false;
    return true;
}

// a door is often in a cell that belongs to the house
bool Footpaths::nearestFree(glm::vec2 p, glm::ivec2& cell) const{
    const glm::ivec2 c = cellOf(p);
    float best = 1e9f;
    for (int y = -2; y <= 2; ++y)
        for (int x = -2; x <= 2; ++x){
            const glm::ivec2 n = c + glm::ivec2(x, y);
            const float d = glm::distance(middle(n), p);
            if (costOf(n) != BLOCKED && d < best){ best = d; cell = n; }
        }
    return best < 1e9f;
}

std::vector<glm::vec2> Footpaths::find(glm::vec2 from, glm::vec2 to) const{
    glm::ivec2 first, last;
    if (!nearestFree(from, first) || !nearestFree(to, last)) return {};
    struct Open{ int estimate, cell; bool operator<(const Open& o) const { return estimate > o.estimate; } };
    std::priority_queue<Open> open;
    std::vector<int> cost(costs.size(), 1 << 30), parent(costs.size(), -1);
    auto index = [](glm::ivec2 c){ return c.y * SIZE + c.x; };
    auto left = [&](glm::ivec2 c){ const glm::ivec2 d = glm::abs(last - c); return 10 * std::max(d.x, d.y) + 4 * std::min(d.x, d.y); };
    cost[index(first)] = 0;
    open.push({left(first), index(first)});
    const int goal = index(last);
    while (!open.empty() && open.top().cell != goal){
        const Open o = open.top();
        open.pop();
        const glm::ivec2 c(o.cell % SIZE, o.cell / SIZE);
        if (o.estimate > cost[o.cell] + left(c)) continue; // there was a shorter one
        for (int i = 0; i < 9; ++i){
            const glm::ivec2 step(i % 3 - 1, i / 3 - 1), n = c + step;
            if (i == 4 || costOf(n) == BLOCKED) continue;
            const bool diagonal = step.x && step.y;
            if (diagonal && (costOf({n.x, c.y}) == BLOCKED || costOf({c.x, n.y}) == BLOCKED)) continue;
            const int all = cost[o.cell] + (diagonal ? 14 : 10) * (costOf(n) + costOf(c)) / 20;
            if (all >= cost[index(n)]) continue;
            cost[index(n)] = all;
            parent[index(n)] = o.cell;
            open.push({all + left(n), index(n)});
        }
    }
    if (open.empty()) return {};
    std::vector<glm::vec2> way = {to};
    for (int c = goal; c != -1; c = parent[c]) way.push_back(middle({c % SIZE, c / SIZE}));
    std::reverse(way.begin(), way.end());
    way[0] = from;
    // rounder: nobody walks in steps of 45 degrees
    for (int round = 0; round < 2; ++round)
        for (size_t i = 1; i + 1 < way.size(); ++i){
            const glm::vec2 p = 0.25f * way[i - 1] + 0.5f * way[i] + 0.25f * way[i + 1];
            if (isFree(p)) way[i] = p;
        }
    way.erase(way.begin());
    return way;
}
