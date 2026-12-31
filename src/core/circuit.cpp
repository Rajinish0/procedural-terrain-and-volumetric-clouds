#include "circuit.h"
#include "cell_cache.h"
#include "homestead.h"
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>
#include <queue>
#include <random>

namespace {
    using glm::vec2;
    using glm::ivec2;

    constexpr float GRID = 8.0f;
    constexpr int   SIZE = (int)(Circuit::REGION / GRID);
    constexpr float STEEPEST = 0.36f, CHEAPEST = 0.45f;
    constexpr int   TRIES = 260;
    const ivec2 WAYS[16] = {{1,0},{2,1},{1,1},{1,2},{0,1},{-1,2},{-1,1},{-2,1},{-1,0},{-2,-1},{-1,-1},{-1,-2},{0,-1},{1,-2},{1,-1},{2,-1}};

    vec2 slopeAt(vec2 p, float r, int octaves){
        return vec2(Village::height(p + vec2(r, 0), octaves) - Village::height(p - vec2(r, 0), octaves),
                    Village::height(p + vec2(0, r), octaves) - Village::height(p - vec2(0, r), octaves)) / (2.0f * r);
    }

    float hash(ivec2 c){
        unsigned v = (unsigned)c.x * 374761393u + (unsigned)c.y * 668265263u;
        v = (v ^ (v >> 13)) * 1274126177u;
        return (float)((v ^ (v >> 16)) & 0xffffu) / 65535.0f;
    }

    // so that the cheapest way isn't a boring one
    float whim(vec2 p){
        p /= 44.0f;
        const ivec2 i(glm::floor(p));
        const vec2 f = glm::smoothstep(vec2(0.0f), vec2(1.0f), p - vec2(i));
        return glm::mix(glm::mix(hash(i), hash(i + ivec2(1, 0)), f.x), glm::mix(hash(i + ivec2(0, 1)), hash(i + ivec2(1, 1)), f.x), f.y);
    }

    // what it costs to drive over each place of a region, 0 where nobody can
    struct Land{
        vec2 corner;
        std::vector<float> costs = std::vector<float>(SIZE * SIZE, 0.0f);
        std::vector<std::shared_ptr<const Village>> villages;
        std::vector<std::shared_ptr<const Stretch>> rails;

        vec2 place(ivec2 c) const { return corner + (vec2(c) + 0.5f) * GRID; }
        float cost(ivec2 c) const { return c.x < 0 || c.y < 0 || c.x >= SIZE || c.y >= SIZE ? 0.0f : costs[c.y * SIZE + c.x]; }
        float toHouse(vec2 p) const {
            float closest = 1e9f;
            for (const auto& v : villages) if (glm::distance(vec2(v->center.x, v->center.z), p) < 130.0f) closest = std::min(closest, v->toHouse(p));
            return closest;
        }
        float toRails(vec2 p) const {
            float closest = 1e9f;
            for (const auto& s : rails) closest = std::min({closest, s->distanceTo(p), s->distanceToStation(p)});
            return closest;
        }
    };

    Land survey(ivec2 region, float water){
        Land land;
        land.corner = vec2(Circuit::firstCell(region)) * Village::CELL;
        const ivec2 first = Circuit::firstCell(region);
        for (int y = 0; y < Circuit::CELLS; ++y) for (int x = 0; x < Circuit::CELLS; ++x){
            auto v = Stretch::planOf(first + ivec2(x, y), water);
            if (v->exists) land.villages.push_back(v);
        }
        for (int y = -1; y <= Circuit::CELLS; ++y) if (Stretch::isLine(first.y + y))
            for (int x = -1; x < Circuit::CELLS; ++x) land.rails.push_back(Stretch::get(first + ivec2(x, y), water));

        for (int y = 0; y < SIZE; ++y) for (int x = 0; x < SIZE; ++x){
            const vec2 p = land.place({x, y});
            const float above = Village::height(p, 5) - water;
            if (above < 0.7f || above > 60.0f) continue;
            const float steep = glm::length(slopeAt(p, 5.0f, 6));
            if (steep > STEEPEST || !Homestead::isFree(p, 9.0f)) continue;
            const float house = land.toHouse(p);
            if (house < 11.0f) continue;
            land.costs[y * SIZE + x] = (CHEAPEST + 1.5f * whim(p)) * (1.0f + 14.0f * steep * steep) + 1.2f * glm::smoothstep(20.0f, 11.0f, house) + 0.8f * glm::smoothstep(1.6f, 0.7f, above);
        }
        // the railway isn't crossed
        for (const auto& s : land.rails) for (const Stretch::Point& q : s->points){
            if (!Stretch::isOpen(q)) continue;
            const vec2 at = (vec2(q.position.x, q.position.z) - land.corner) / GRID - 0.5f;
            const ivec2 c(glm::round(at));
            for (int j = -2; j <= 2; ++j) for (int i = -2; i <= 2; ++i){
                const ivec2 n = c + ivec2(i, j);
                if (n.x >= 0 && n.y >= 0 && n.x < SIZE && n.y < SIZE && glm::distance(vec2(n), at) * GRID < 14.0f) land.costs[n.y * SIZE + n.x] = 0.0f;
            }
        }
        return land;
    }

    // The cheapest way between two places, A*. taken: other parts of the track are there. Empty if there is none
    std::vector<ivec2> search(const Land& land, ivec2 from, ivec2 to, const std::vector<unsigned char>& taken){
        std::vector<float> best(SIZE * SIZE, 1e18f);
        std::vector<int> parent(SIZE * SIZE, -1);
        using Open = std::pair<float, int>;
        std::priority_queue<Open, std::vector<Open>, std::greater<Open>> queue;
        auto left = [&](ivec2 c){ return CHEAPEST * glm::distance(vec2(c), vec2(to)); };
        const int begin = from.y * SIZE + from.x, end = to.y * SIZE + to.x;
        best[begin] = 0.0f;
        queue.push({left(from), begin});
        while (!queue.empty()){
            const auto [estimate, here] = queue.top();
            queue.pop();
            if (here == end) break;
            const ivec2 c(here % SIZE, here / SIZE);
            if (estimate > best[here] + left(c) + 1e-3f) continue; // there was a better one
            for (const ivec2 way : WAYS){
                const ivec2 next = c + way;
                const float there = land.cost(next);
                if (there <= 0.0f) continue;
                if (std::abs(way.x) + std::abs(way.y) == 3 && land.cost(c + way / 2) <= 0.0f) continue; // not over a corner
                const int n = next.y * SIZE + next.x;
                if (taken[n]) continue;
                const float sum = best[here] + 0.5f * (land.cost(c) + there) * glm::length(vec2(way));
                if (sum >= best[n]) continue;
                best[n] = sum;
                parent[n] = here;
                queue.push({sum + left(next), n});
            }
        }
        std::vector<ivec2> way;
        if (best[end] > 1e17f) return way;
        for (int s = end; s >= 0; s = parent[s]) way.push_back({s % SIZE, s / SIZE});
        std::reverse(way.begin(), way.end());
        return way;
    }

    // A closed way through all of these places that keeps away from itself. Empty if there is none
    std::vector<vec2> connect(const Land& land, const std::vector<ivec2>& corners){
        std::vector<unsigned char> taken(SIZE * SIZE, 0);
        std::vector<ivec2> all;
        const int n = (int)corners.size();
        for (int i = 0; i < n; ++i){
            const ivec2 from = corners[i], to = corners[(i + 1) % n];
            std::vector<unsigned char> blocked = taken;
            auto open = [&](ivec2 p){ // the last leg ends there, a bit of room to get away
                for (int y = -2; y <= 2; ++y) for (int x = -2; x <= 2; ++x){
                    const ivec2 q = glm::clamp(p + ivec2(x, y), ivec2(0), ivec2(SIZE - 1));
                    blocked[q.y * SIZE + q.x] = 0;
                }
            };
            open(from);
            open(to);
            const std::vector<ivec2> leg = search(land, from, to, blocked);
            if (leg.size() < 5) return {};
            all.insert(all.end(), leg.begin(), leg.end() - 1);
            for (ivec2 p : leg) for (int y = -3; y <= 3; ++y) for (int x = -3; x <= 3; ++x){
                const ivec2 q = p + ivec2(x, y);
                if (x * x + y * y < 12 && q.x >= 0 && q.y >= 0 && q.x < SIZE && q.y < SIZE) taken[q.y * SIZE + q.x] = 1;
            }
        }
        std::vector<vec2> way;
        for (ivec2 p : all) way.push_back(land.place(p));
        return way;
    }

    // the places that belong together, 0 where nobody can drive
    std::vector<int> findIslands(const Land& land, std::vector<int>& sizes){
        std::vector<int> island(SIZE * SIZE, 0), stack;
        sizes = {0};
        for (int i = 0; i < SIZE * SIZE; ++i){
            if (island[i] || land.costs[i] <= 0.0f) continue;
            const int id = (int)sizes.size();
            sizes.push_back(0);
            island[i] = id;
            stack = {i};
            while (!stack.empty()){
                const ivec2 c(stack.back() % SIZE, stack.back() / SIZE);
                stack.pop_back();
                ++sizes[id];
                for (int k = 0; k < 16; k += 4){
                    const ivec2 n = c + WAYS[k];
                    if (land.cost(n) <= 0.0f || island[n.y * SIZE + n.x]) continue;
                    island[n.y * SIZE + n.x] = id;
                    stack.push_back(n.y * SIZE + n.x);
                }
            }
        }
        return island;
    }

    // points in equal distances on a closed line
    std::vector<vec2> resample(const std::vector<vec2>& way, float step){
        const size_t n = way.size();
        float length = 0.0f;
        for (size_t i = 0; i < n; ++i) length += glm::distance(way[i], way[(i + 1) % n]);
        const int count = std::max((int)std::round(length / step), 3);
        std::vector<vec2> result;
        size_t i = 0;
        float before = 0.0f;
        for (int k = 0; k < count; ++k){
            const float wanted = length * k / count;
            float d;
            while (i + 1 < n && before + (d = glm::distance(way[i], way[(i + 1) % n])) < wanted){ before += d; ++i; }
            d = glm::distance(way[i], way[(i + 1) % n]);
            result.push_back(glm::mix(way[i], way[(i + 1) % n], glm::clamp((wanted - before) / std::max(d, 1e-4f), 0.0f, 1.0f)));
        }
        return result;
    }

    float curveAt(const std::vector<vec2>& way, int i, int reach){
        const int n = (int)way.size();
        const vec2 a = way[(i - reach + n) % n], b = way[i], c = way[(i + reach) % n], u = b - a, v = c - b;
        return 2.0f * (u.x * v.y - u.y * v.x) / std::max(glm::length(u) * glm::length(v) * glm::distance(a, c), 1e-4f);
    }

    // Is it as gentle as the grid has promised? The lower, the better, negative when it isn't good enough
    float judge(const Land& land, const std::vector<vec2>& way, float water){
        const int n = (int)way.size();
        const float length = n * Circuit::STEP;
        if (length < Circuit::SHORTEST || length > Circuit::LONGEST) return -1.0f;
        float effort = 0.0f, turned = 0.0f, lowest = 1e9f, highest = -1e9f;
        std::vector<float> heights(n);
        for (int i = 0; i < n; ++i) heights[i] = Village::height(way[i]);
        for (int i = 0; i < n; ++i){
            const vec2 p = way[i], along = glm::normalize(way[(i + 1) % n] - way[(i + n - 1) % n]), right(-along.y, along.x);
            const vec2 slope = slopeAt(p, 3.0f, 7);
            const float up = std::fabs(glm::dot(slope, along)), side = std::fabs(glm::dot(slope, right)), h = Village::height(p, 7) - water;
            if (up > 0.40f || side > 0.33f) return -1.0f;
            for (float x : {-Circuit::HALF, Circuit::HALF}) if (Village::height(p + right * x, 7) - water < 0.35f) return -1.0f;
            if (i % 3 == 0 && (land.toHouse(p) < 8.0f || land.toRails(p) < 9.5f || !Homestead::isFree(p, 6.0f))) return -1.0f;
            effort += 1.5f * up * up + 9.0f * side * side;
            const float bump = (heights[(i + 2) % n] - 2.0f * heights[i] + heights[(i + n - 2) % n]) / (4.0f * Circuit::STEP * Circuit::STEP);
            if (std::fabs(bump) > 0.085f) return -1.0f; // hills are fine, steps are not
            effort += 90.0f * bump * bump;
            const float curve = std::fabs(curveAt(way, i, 3));
            if (curve > 1.0f / Circuit::HAIRPIN) return -1.0f;
            turned += curve * Circuit::STEP;
            lowest = std::min(lowest, h);
            highest = std::max(highest, h);
        }
        // not next to itself
        for (int i = 0; i < n; i += 4) for (int k = i + 20; k < n; k += 4)
            if (std::min(k - i, n - k + i) > 20 && glm::distance(way[i], way[k]) < 3.6f * Circuit::HALF) return -1.0f;
        return 1.0f + 4.0f * effort / n + 0.9f * std::fabs(length - 820.0f) / 820.0f - 0.05f * std::min(turned - glm::two_pi<float>(), 8.0f)
             - 0.45f * glm::smoothstep(2.0f, 16.0f, highest - lowest);
    }
}

Circuit Circuit::build(ivec2 region, float water){
    const Land land = survey(region, water);
    std::vector<int> sizes;
    const std::vector<int> island = findIslands(land, sizes);
    std::vector<int> places;
    for (int i = 0; i < SIZE * SIZE; ++i) if (sizes[island[i]] > 220) places.push_back(i);

    std::vector<vec2> best;
    float lowest = 1e9f;
    std::mt19937 generator((unsigned)region.x * 73856093u ^ (unsigned)region.y * 19349663u ^ 5u);
    auto random = [&](int n){ return (int)(generator() % (unsigned)n); };
    for (int attempt = 0; attempt < TRIES && !places.empty(); ++attempt){
        // a few places not far from each other
        const int first = places[random((int)places.size())], count = 3 + random(3);
        const ivec2 middle(first % SIZE, first / SIZE);
        std::vector<ivec2> corners;
        const int reach = 8 + random(18);
        for (int k = 0; k < 40 && (int)corners.size() < count; ++k){
            const ivec2 p = middle + ivec2(random(2 * reach + 1), random(2 * reach + 1)) - reach;
            if (land.cost(p) <= 0.0f || island[p.y * SIZE + p.x] != island[first]) continue;
            if (std::all_of(corners.begin(), corners.end(), [&](ivec2 q){ return glm::distance(vec2(p), vec2(q)) > 8.0f; })) corners.push_back(p);
        }
        if (corners.size() < 3) continue;
        vec2 center(0.0f);
        for (ivec2 p : corners) center += vec2(p) / (float)corners.size();
        std::sort(corners.begin(), corners.end(), [&](ivec2 a, ivec2 b){ return std::atan2(a.y - center.y, a.x - center.x) < std::atan2(b.y - center.y, b.x - center.x); });

        std::vector<vec2> way = connect(land, corners);
        if (way.empty() || way.size() * GRID > 1.3f * LONGEST) continue;
        way = resample(way, 4.0f);
        for (int round = 0; round < 90; ++round){ // gentle curves
            if (round >= 14 && round % 6 == 2){
                float sharpest = 0.0f;
                for (int i = 0; i < (int)way.size(); ++i) sharpest = std::max(sharpest, std::fabs(curveAt(way, i, 1)));
                if (sharpest < 1.0f / TIGHTEST) break;
            }
            std::vector<vec2> next = way;
            const size_t n = way.size();
            for (size_t i = 0; i < n; ++i) next[i] = 0.25f * way[(i + n - 1) % n] + 0.5f * way[i] + 0.25f * way[(i + 1) % n];
            way.swap(next);
        }
        way = resample(way, STEP);
        const float score = judge(land, way, water);
        if (score < 0.0f || score >= lowest) continue;
        lowest = score;
        best = way;
    }

    Circuit c;
    if (best.empty()) return c;
    // it starts where it is straight and level
    const int n = (int)best.size();
    if (hash(region * 7) < 0.5f) std::reverse(best.begin(), best.end()); // not always clockwise
    int start = 0;
    float calmest = 1e9f;
    for (int i = 0; i < n; ++i){
        float rough = 0.0f;
        for (int k = -14; k <= 14; ++k){
            const int j = (i + k + n) % n;
            rough += 6.0f * std::fabs(curveAt(best, j, 3)) + glm::length(slopeAt(best[j], 3.0f, 6));
        }
        if (rough < calmest){ calmest = rough; start = i; }
    }
    std::rotate(best.begin(), best.begin() + start, best.end());
    for (int i = 0; i < n; ++i){
        const vec2 p = best[i];
        c.points.push_back({{p.x, Village::height(p), p.y}, glm::normalize(best[(i + 1) % n] - best[(i + n - 1) % n]), curveAt(best, i, 3)});
        c.length += glm::distance(p, best[(i + 1) % n]);
        c.lo = glm::min(c.lo, p);
        c.hi = glm::max(c.hi, p);
    }
    return c;
}

std::shared_ptr<const Circuit> Circuit::get(ivec2 region, float water){
    static CellCache<std::shared_ptr<const Circuit>> cache(40);
    return cache.get(region, [&]{ return std::make_shared<const Circuit>(build(region, water)); });
}

ivec2 Circuit::regionOf(vec2 p){ return ivec2(glm::floor((p / Village::CELL + SHIFT) / (float)CELLS)); }

ivec2 Circuit::firstCell(ivec2 region){ return region * CELLS - ivec2(SHIFT); }

std::shared_ptr<const Circuit> Circuit::around(ivec2 cell, float margin, float water){
    const vec2 lo = vec2(cell) * Village::CELL - margin, hi = lo + Village::CELL + 2.0f * margin;
    auto c = get(regionOf((vec2(cell) + 0.5f) * Village::CELL), water); // none comes that close to the edge of its region
    return c->exists() && c->hi.x > lo.x && c->lo.x < hi.x && c->hi.y > lo.y && c->lo.y < hi.y ? c : nullptr;
}

Circuit::Point Circuit::at(float distance) const{
    const float n = (float)points.size();
    float t = distance / length * n;
    t -= std::floor(t / n) * n;
    const int i = std::min((int)t, (int)n - 1);
    const Point &a = points[i], &b = points[(i + 1) % points.size()];
    Point p;
    p.position = glm::mix(a.position, b.position, t - i);
    p.along = glm::normalize(glm::mix(a.along, b.along, t - i));
    p.curve = glm::mix(a.curve, b.curve, t - i);
    return p;
}

float Circuit::distanceTo(vec2 p, float reach, float* along, float* aside) const{
    if (!exists() || p.x < lo.x - reach || p.y < lo.y - reach || p.x > hi.x + reach || p.y > hi.y + reach) return 1e9f;
    int nearest = 0;
    float closest = 1e18f;
    for (int i = 0; i < (int)points.size(); ++i){
        const vec2 d = vec2(points[i].position.x, points[i].position.z) - p;
        const float q = glm::dot(d, d);
        if (q < closest){ closest = q; nearest = i; }
    }
    const Point& q = points[nearest];
    const vec2 off = p - vec2(q.position.x, q.position.z);
    const float step = length / points.size(), ahead = glm::clamp(glm::dot(off, q.along), -step, step), side = glm::dot(off, vec2(-q.along.y, q.along.x));
    const float d = std::sqrt(std::max(closest - ahead * ahead, side * side));
    if (d > reach) return 1e9f;
    if (along){ *along = nearest * step + ahead; if (*along < 0.0f) *along += length; }
    if (aside) *aside = side;
    return d;
}
