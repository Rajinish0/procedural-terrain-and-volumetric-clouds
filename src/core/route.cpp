#include "route.h"
#include <algorithm>
#include <cmath>

void Route::fly(glm::vec2 from, glm::vec2 to){
    searching = failed = false;
    target = glm::vec2(1e9f); // the boat has to search again
    points = {from, to};
}

void Route::sail(glm::vec2 from, glm::vec2 to, int cells){
    if (glm::distance(to, target) > 0.5f){
        points.clear();
        start(from, to);
    }
    else if (!searching && !failed && !points.empty()){
        float distance;
        nextPoint(from, &distance);
        if (distance > ASTRAY) start(from, to); // the old one stays until the new one is found
    }

    for (; searching && cells > 0; --cells){
        while (!open.empty() && nodes[key(open.top().cell)].closed) open.pop();
        if (open.empty() || visited >= LIMIT){
            searching = false;
            failed = true;
            points.clear();
            return;
        }
        const glm::ivec2 c = open.top().cell;
        open.pop();
        ++visited;
        if (c == first){ finish(); return; }
        Node& node = nodes[key(c)];
        node.closed = true;
        const float cost = node.cost;
        for (int i = 0; i < 9; ++i){
            const glm::ivec2 step(i % 3 - 1, i / 3 - 1), n = c + step;
            if (i == 4) continue;
            const float d = cellDepth(n);
            if (d < neededDepth) continue;
            const float length = step.x && step.y ? 1.41421f : 1.0f;
            // not between two rocks, and rather not close to the shore
            if (step.x && step.y && (cellDepth({n.x, c.y}) < neededDepth || cellDepth({c.x, n.y}) < neededDepth)) continue;
            const float all = cost + length * (d < neededDepth + 1.5f ? 2.0f : 1.0f);
            auto [it, isNew] = nodes.try_emplace(key(n), Node{all, c, false});
            if (!isNew){
                if (it->second.closed || it->second.cost <= all) continue;
                it->second.cost = all;
                it->second.parent = c;
            }
            const glm::vec2 left = glm::abs(glm::vec2(first - n));
            open.push({all + std::max(left.x, left.y) + 0.41421f * std::min(left.x, left.y), n});
        }
    }
}

void Route::start(glm::vec2 from, glm::vec2 to){
    begin = from;
    target = to;
    nodes.clear();
    open = {};
    visited = 0;
    if (depths.size() > 200000) depths.clear();
    failed = !nearestWater(from, first) || !nearestWater(to, last);
    searching = !failed;
    if (failed){ points.clear(); return; }
    // backwards, because then it ends early when the target is at a small lake
    nodes[key(last)] = {0.0f, last, false};
    open.push({0.0f, last});
}

void Route::finish(){
    searching = false;
    std::vector<glm::vec2> all = {begin};
    for (glm::ivec2 c = first; c != last; c = nodes[key(c)].parent) all.push_back(middle(c));
    all.push_back(target);

    // the grid makes corners where none are needed
    points = {all.front()};
    for (size_t i = 0; i + 1 < all.size();){
        size_t next = i + 1;
        for (size_t k = i + 2; k < all.size() && isFree(all[i], all[k]); ++k) next = k;
        points.push_back(all[next]);
        i = next;
    }
    nodes.clear();
    open = {};
}

float Route::cellDepth(glm::ivec2 c){
    auto [it, isNew] = depths.try_emplace(key(c), 0.0f);
    if (isNew) it->second = depth(middle(c));
    return it->second;
}

bool Route::nearestWater(glm::vec2 p, glm::ivec2& cell){
    const glm::ivec2 c = glm::ivec2(glm::floor(p / CELL));
    float best = 1e9f;
    for (int y = -3; y <= 3; ++y)
        for (int x = -3; x <= 3; ++x){
            const glm::ivec2 n = c + glm::ivec2(x, y);
            const float d = glm::distance(middle(n), p);
            if (d < best && cellDepth(n) >= neededDepth){ best = d; cell = n; }
        }
    return best < 1e9f;
}

bool Route::isFree(glm::vec2 a, glm::vec2 b){
    const float length = glm::distance(a, b);
    if (length < 0.01f) return true;
    const glm::vec2 dir = (b - a) / length, side = glm::vec2(-dir.y, dir.x) * 3.0f;
    for (float t = 0.0f; t < length; t += 4.0f){
        const glm::vec2 p = a + dir * t;
        if (cellDepth(glm::ivec2(glm::floor((p - side) / CELL))) < neededDepth ||
            cellDepth(glm::ivec2(glm::floor((p + side) / CELL))) < neededDepth) return false;
    }
    return true;
}

// the point to go to next, and how far it is to the route
size_t Route::nextPoint(glm::vec2 p, float* distance) const{
    size_t next = 0;
    float best = 1e9f;
    for (size_t i = 0; i + 1 < points.size(); ++i){
        const glm::vec2 way = points[i + 1] - points[i];
        const float t = glm::clamp(glm::dot(p - points[i], way) / std::max(glm::dot(way, way), 0.001f), 0.0f, 1.0f);
        const float d = glm::distance(points[i] + way * t, p);
        if (d > best) continue;
        best = d;
        next = i + 1;
    }
    if (distance) *distance = best;
    return next;
}

std::vector<glm::vec2> Route::dots(glm::vec2 p, float spacing, float radius) const{
    std::vector<glm::vec2> result;
    if (points.size() < 2) return result;
    const size_t next = nextPoint(p);
    float left = spacing; // counted from the target, that is why they don't move
    for (size_t i = points.size() - 1; i >= next; --i){
        const glm::vec2 from = points[i], to = i == next ? p : points[i - 1];
        const float length = glm::distance(from, to);
        for (; left < length; left += spacing){
            const glm::vec2 dot = glm::mix(from, to, left / length);
            if (glm::distance(dot, p) < radius) result.push_back(dot);
        }
        left -= length;
    }
    return result;
}
