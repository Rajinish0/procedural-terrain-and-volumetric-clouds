#include "track.h"
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>
#include <future>
#include <map>
#include <mutex>
#include <queue>

namespace {
    using glm::vec2;
    using glm::vec3;
    constexpr float WIDE = 2.3f; // half of the bed, the ground has to be lower there

    float ground(vec2 p, int octaves = 7){ return Village::height(p, octaves); }
    vec2 across(vec2 along){ return {-along.y, along.x}; } // to the right

    // the highest ground below the track
    float highest(vec2 p, vec2 along){
        const vec2 right = across(along);
        float h = -1e9f;
        for (float x : {-WIDE, -0.5f * WIDE, 0.0f, 0.5f * WIDE, WIDE}) h = std::max(h, ground(p + right * x, 8));
        return h;
    }

    // the villages without the light on the ground, that takes the longest
    template <typename T>
    class Cache{
    public:
        template <typename Make>
        T get(glm::ivec2 cell, Make make){
            std::promise<T> promise;
            std::shared_future<T> future;
            bool mine = false;
            {
                std::lock_guard<std::mutex> lock(mutex);
                auto it = entries.find({cell.x, cell.y});
                if (it == entries.end()){
                    if (entries.size() > 260) forget();
                    it = entries.emplace(std::pair(cell.x, cell.y), Entry{promise.get_future().share(), 0}).first;
                    mine = true;
                }
                it->second.used = ++counter;
                future = it->second.value;
            }
            if (mine) promise.set_value(make());
            return future.get();
        }
    private:
        struct Entry{ std::shared_future<T> value; unsigned long long used; };
        void forget(){ // the ones that nobody has asked for since long
            for (auto it = entries.begin(); it != entries.end();)
                it = it->second.used + 2000 < counter && it->second.value.wait_for(std::chrono::seconds(0)) == std::future_status::ready ? entries.erase(it) : std::next(it);
        }
        std::mutex mutex;
        std::map<std::pair<int, int>, Entry> entries;
        unsigned long long counter = 0;
    };

    std::shared_ptr<const Village> villageOf(glm::ivec2 cell, float water){
        static Cache<std::shared_ptr<const Village>> cache;
        return cache.get(cell, [&]{ return std::make_shared<const Village>(Village::generate(cell, water, true)); });
    }

    // sixteen directions on the grid, in order
    const glm::ivec2 WAYS[16] = {{1,0},{2,1},{1,1},{1,2},{0,1},{-1,2},{-1,1},{-2,1},{-1,0},{-2,-1},{-1,-1},{-1,-2},{0,-1},{1,-2},{1,-1},{2,-1}};

    int wayOf(vec2 along){
        int best = 0;
        for (int i = 1; i < 16; ++i)
            if (glm::dot(glm::normalize(vec2(WAYS[i])), along) > glm::dot(glm::normalize(vec2(WAYS[best])), along)) best = i;
        return best;
    }

    // The cheapest way over the land. Without backwards it never goes to the west, so there are no loops.
    // Empty if there is no way
    std::vector<vec2> search(vec2 a, vec2 da, vec2 b, vec2 db, bool backwards, const std::vector<std::shared_ptr<const Village>>& villages, float water){
        constexpr float GRID = 12.0f; // with it a turn has a radius of 30 at least, and then it is smoothed
        const vec2 lo = glm::min(a, b) - vec2(110.0f, 190.0f), hi = glm::max(a, b) + vec2(110.0f, 190.0f);
        const glm::ivec2 size = glm::ivec2((hi - lo) / GRID) + 1;
        std::vector<float> costs(size.x * size.y, -1.0f);
        auto place = [&](glm::ivec2 c){ return lo + vec2(c) * GRID; };
        auto costAt = [&](glm::ivec2 c){
            float& cost = costs[c.y * size.x + c.x];
            if (cost >= 0.0f) return cost;
            const vec2 p = place(c);
            const float h = ground(p, 5) - water, r = 5.0f;
            const vec2 slope = vec2(ground(p + vec2(r, 0), 5) - ground(p - vec2(r, 0), 5), ground(p + vec2(0, r), 5) - ground(p - vec2(0, r), 5)) / (2.0f * r);
            cost = 1.0f + 0.9f * std::min(glm::length(slope), 1.2f);
            if (h < 1.5f) cost += 1.6f * glm::smoothstep(1.5f, -1.5f, h) + 2.4f * glm::smoothstep(-2.0f, -12.0f, h);
            else cost += 0.045f * std::max(h - 14.0f, 0.0f);
            float house = 1e9f;
            for (const auto& v : villages) if (glm::distance(vec2(v->center.x, v->center.z), p) < 120.0f) house = std::min(house, v->toHouse(p));
            cost += 40.0f * glm::smoothstep(11.0f, 5.0f, house) + 1.5f * glm::smoothstep(20.0f, 10.0f, house);
            return cost;
        };

        struct Open{ float estimate; int state; bool operator<(const Open& o) const { return estimate > o.estimate; } };
        std::vector<float> best(costs.size() * 16, 1e18f);
        std::vector<int> parent(best.size(), -1);
        std::priority_queue<Open> open;
        auto cellOf = [&](vec2 p){ return glm::clamp(glm::ivec2(glm::round((p - lo) / GRID)), glm::ivec2(0), size - 1); };
        auto stateOf = [&](glm::ivec2 c, int way){ return (c.y * size.x + c.x) * 16 + way; };
        const glm::ivec2 goal = cellOf(b);
        const int goalWay = wayOf(db), start = stateOf(cellOf(a), wayOf(da));
        best[start] = 0.0f;
        open.push({0.0f, start});
        int end = -1;
        while (!open.empty()){
            const Open o = open.top();
            open.pop();
            const int way = o.state % 16;
            const glm::ivec2 c((o.state / 16) % size.x, (o.state / 16) / size.x);
            const float here = best[o.state];
            if (o.estimate > here + glm::distance(vec2(c), vec2(goal)) * GRID + 0.01f) continue; // there was a better one
            const int off = std::abs((way - goalWay + 24) % 16 - 8);
            if (std::max(std::abs(c.x - goal.x), std::abs(c.y - goal.y)) <= 1 && off <= 1){ end = o.state; break; }
            for (int turn = -1; turn <= 1; ++turn){
                const int next = (way + turn + 16) % 16;
                const glm::ivec2 n = c + WAYS[next];
                if (!backwards && WAYS[next].x < 0) continue;
                if (n.x < 0 || n.y < 0 || n.x >= size.x || n.y >= size.y) continue;
                const float way2 = glm::length(vec2(WAYS[next])) * GRID;
                const float cost = here + way2 * 0.5f * (costAt(c) + costAt(n)) + (turn ? 16.0f : 0.0f);
                const int s = stateOf(n, next);
                if (cost >= best[s]) continue;
                best[s] = cost;
                parent[s] = o.state;
                open.push({cost + glm::distance(vec2(n), vec2(goal)) * GRID, s});
            }
        }
        std::vector<vec2> way;
        for (int s = end; s >= 0; s = parent[s]) way.push_back(place({(s / 16) % size.x, (s / 16) / size.x}));
        std::reverse(way.begin(), way.end());
        return way;
    }

    // Like a thin piece of wood that is pulled towards the points: it minimizes its bending and the distance to them.
    // The first and the last ones can't move, so there is no kink. reach: how many points one of them pulls along
    std::vector<vec2> bend(const std::vector<vec2>& points, int fixed, float reach){
        const int n = (int)points.size(), m = n - 2 * fixed;
        if (m < 1) return points;
        const double pull = std::pow(1.0 / reach, 4.0);
        std::vector<glm::dvec3> matrix(m, glm::dvec3(pull, 0.0, 0.0)); // the diagonal and the two next to it
        std::vector<glm::dvec2> right(m);
        for (int i = 0; i < m; ++i) right[i] = pull * glm::dvec2(points[i + fixed]);
        for (int j = fixed - 1; j <= n - fixed; ++j){ // a - 2b + c should be 0
            const double weight[] = {1.0, -2.0, 1.0};
            for (int k = 0; k < 3; ++k) for (int l = 0; l < 3; ++l){
                const int row = j - 1 + k - fixed, column = j - 1 + l - fixed;
                if (row < 0 || row >= m) continue;
                if (column < 0 || column >= m) right[row] -= weight[k] * weight[l] * glm::dvec2(points[column + fixed]);
                else if (column >= row) matrix[row][column - row] += weight[k] * weight[l];
            }
        }
        for (int i = 0; i < m; ++i) for (int k = 1; k <= 2 && i + k < m; ++k){ // it is symmetric
            const double factor = matrix[i][k] / matrix[i][0];
            for (int l = k; l <= 2; ++l) matrix[i + k][l - k] -= factor * matrix[i][l];
            right[i + k] -= factor * right[i];
        }
        std::vector<vec2> result = points;
        std::vector<glm::dvec2> x(m);
        for (int i = m - 1; i >= 0; --i){
            glm::dvec2 sum = right[i];
            for (int k = 1; k <= 2 && i + k < m; ++k) sum -= matrix[i][k] * x[i + k];
            x[i] = sum / matrix[i][0];
            result[i + fixed] = vec2(x[i]);
        }
        return result;
    }

    std::vector<vec2> resample(const std::vector<vec2>& way, float step){
        float length = 0.0f;
        for (size_t i = 1; i < way.size(); ++i) length += glm::distance(way[i - 1], way[i]);
        const int n = std::max((int)std::round(length / step), 1);
        std::vector<vec2> result = {way.front()};
        size_t i = 1;
        float before = 0.0f;
        for (int k = 1; k < n; ++k){
            const float wanted = length * k / n;
            while (i + 1 < way.size() && before + glm::distance(way[i - 1], way[i]) < wanted){ before += glm::distance(way[i - 1], way[i]); ++i; }
            result.push_back(glm::mix(way[i - 1], way[i], glm::clamp((wanted - before) / std::max(glm::distance(way[i - 1], way[i]), 1e-4f), 0.0f, 1.0f)));
        }
        result.push_back(way.back());
        return result;
    }
}

Stop Stretch::findStop(glm::ivec2 cell, float water){
    const std::shared_ptr<const Village> village = villageOf(cell, water);
    const vec2 corner = vec2(cell) * Village::CELL;
    const vec2 middle = village->exists ? vec2(village->center.x, village->center.z) : corner + 0.5f * Village::CELL;
    Stop stop;
    float best = 1e18f;
    // a straight and level place next to the houses
    for (float r = village->exists ? 8.0f : 0.0f; r < (village->exists ? 78.0f : 105.0f); r += 7.0f){
        const int count = std::max((int)(r * 0.8f), 1);
        for (int k = 0; k < count; ++k){
            const float a = glm::two_pi<float>() * k / count;
            const vec2 p = middle + r * vec2(std::cos(a), std::sin(a));
            if (p.x < corner.x + 68.0f || p.x > corner.x + Village::CELL - 68.0f) continue; // room for curves between two of them
            const float here = ground(p, 5) - water;
            if (here < -3.0f || here > 45.0f) continue;
            for (int d = -3; d <= 3; ++d){
                const float turned = d * 0.36f;
                const vec2 along(std::cos(turned), std::sin(turned));
                float top = -1e9f, bottom = 1e9f, house = 1e9f;
                for (float t = -0.5f; t <= 0.51f; t += 0.125f){
                    const vec2 q = p + along * t * Stop::LENGTH;
                    for (float x : {-3.5f, 0.0f, 3.5f}){
                        const float h = ground(q + across(along) * x, 5) - water;
                        top = std::max(top, h);
                        bottom = std::min(bottom, h);
                    }
                    if (village->exists) house = std::min(house, village->toHouse(q));
                }
                if (house < 4.8f) continue;
                const float score = 1.3f * (top - bottom) + 0.05f * r + 1.2f * std::fabs((float)d) * 0.36f + 1.6f * std::max(top - 8.0f, 0.0f) + 2.5f * std::max(1.2f - bottom, 0.0f)
                                  + 0.02f * std::max(house - 14.0f, 0.0f);
                if (score >= best) continue;
                best = score;
                stop.position = {p.x, 0.0f, p.y};
                stop.along = along;
                stop.station = village->exists;
            }
        }
    }
    if (best > 1e17f) stop.position = {middle.x, 0.0f, middle.y};
    const vec2 p(stop.position.x, stop.position.z);
    float height = water + 2.4f;
    for (float t = -0.5f; t <= 0.5f; t += 0.05f) height = std::max(height, highest(p + stop.along * t * Stop::LENGTH, stop.along) + BED);
    // Too high up for a train: then it goes through below that place, without a station
    if (height > water + 17.0f){ stop.station = false; height = water + 13.0f; }
    stop.position.y = height;
    // the platform is on the side of the village
    stop.side = glm::dot(middle - p, across(stop.along)) > 0.0f ? 1.0f : -1.0f;
    return stop;
}

Stretch Stretch::build(glm::ivec2 cell, float water){
    Stretch s;
    s.from = findStop(cell, water);
    s.to = findStop(cell + glm::ivec2(1, 0), water);
    std::vector<std::shared_ptr<const Village>> villages;
    for (int i = 0; i < 2; ++i) for (int j = -1; j <= 1; ++j){
        auto v = villageOf(cell + glm::ivec2(i, j), water);
        if (v->exists) villages.push_back(v);
    }

    // --- seen from above
    const vec2 a(s.from.position.x, s.from.position.z), b(s.to.position.x, s.to.position.z);
    const float half = Stop::LENGTH * 0.5f;
    const vec2 begin = a + s.from.along * (half + 10.0f), end = b - s.to.along * (half + 10.0f);
    std::vector<vec2> way = search(begin, s.from.along, end, s.to.along, false, villages, water);
    if (way.empty()) way = search(begin, s.from.along, end, s.to.along, true, villages, water);
    if (way.size() > 1){ way.erase(way.begin()); way.pop_back(); } // only roughly at the ends
    way.insert(way.begin(), begin);
    way.push_back(end);
    way.insert(way.begin(), a);
    way.push_back(b);
    way = resample(way, STEP);
    // Gentle curves. The ends stay straight
    const int n = (int)way.size();
    const int fixed = (int)(half / STEP);
    const std::vector<vec2> rough = way;
    for (float reach = 9.0f; reach < 60.0f; reach *= 1.25f){
        way = bend(rough, fixed, reach);
        float tightest = 1e9f;
        for (int i = 1; i < n - 1; ++i) tightest = std::min(tightest, STEP * STEP / std::max(glm::length(way[i - 1] - 2.0f * way[i] + way[i + 1]), 1e-6f));
        if (tightest > TIGHTEST) break;
    }
    way = resample(way, STEP);

    const int count = (int)way.size();
    std::vector<float> top(count), wet(count);
    s.points.resize(count);
    for (int i = 0; i < count; ++i){
        const vec2 along = i == 0 ? s.from.along : i == count - 1 ? s.to.along : glm::normalize(way[i + 1] - way[i - 1]);
        s.points[i].along = along;
        s.points[i].ground = top[i] = highest(way[i], along);
        wet[i] = water - ground(way[i], 6);
        if (i) s.length += glm::distance(way[i - 1], way[i]);
        s.lo = glm::min(s.lo, way[i]);
        s.hi = glm::max(s.hi, way[i]);
    }

    // --- Seen from the side. It would like to be on the ground, but not below it, and high above the water.
    // Where a mountain is too steep for that, it goes through
    std::vector<float> wanted(count);
    // two stops can be close together and at different heights
    const float steep = std::max(STEEPEST, 1.08f * std::fabs(s.from.position.y - s.to.position.y) / std::max(s.length - 2.0f * half - 20.0f, 1.0f));
    // a stop is level, and behind it the slope begins gently
    auto ramp = [&](int i){ const float d = std::max(i * STEP - half, 0.0f); return steep * (std::sqrt(d * d + 100.0f) - 10.0f); };
    for (int i = 0; i < count; ++i){
        wanted[i] = std::max(top[i] + BED + 0.10f, water + 2.4f);
        if (wet[i] > 1.0f) wanted[i] = std::max(wanted[i], water + 2.4f + 11.0f * glm::smoothstep(1.0f, 4.0f, wet[i]));
        wanted[i] = std::min(wanted[i], std::min(s.from.position.y + ramp(i), s.to.position.y + ramp(count - 1 - i)));
    }
    // the highest track that isn't too steep and never above the ground, and the lowest one that is never below it
    auto below = [&](std::vector<float> h){
        for (int i = 1; i < count; ++i) h[i] = std::min(h[i], h[i - 1] + steep * STEP);
        for (int i = count - 2; i >= 0; --i) h[i] = std::min(h[i], h[i + 1] + steep * STEP);
        return h;
    };
    auto above = [&](std::vector<float> h){
        for (int i = 1; i < count; ++i) h[i] = std::max(h[i], h[i - 1] - steep * STEP);
        for (int i = count - 2; i >= 0; --i) h[i] = std::max(h[i], h[i + 1] - steep * STEP);
        return h;
    };
    const std::vector<float> low = below(wanted);
    for (int i = 0; i < count; ++i) if (wanted[i] - low[i] > 12.0f) wanted[i] = low[i];
    std::vector<float> height = above(wanted);
    for (int i = 0; i < count; ++i) if (std::min(i, count - 1 - i) * STEP <= half) height[i] = i < count / 2 ? s.from.position.y : s.to.position.y;
    for (int i = 0; i < count; ++i){
        height[i] = glm::clamp(height[i], s.from.position.y - ramp(i), s.from.position.y + ramp(i));
        height[i] = glm::clamp(height[i], s.to.position.y - ramp(count - 1 - i), s.to.position.y + ramp(count - 1 - i));
    }
    for (int round = 0; round < 40; ++round){ // no kinks
        std::vector<float> next = height;
        for (int i = fixed; i < count - fixed; ++i) next[i] = 0.25f * height[i - 1] + 0.5f * height[i] + 0.25f * height[i + 1];
        height.swap(next);
    }
    for (int i = 0; i < count; ++i){
        Point& p = s.points[i];
        p.position = {way[i].x, height[i], way[i].y};
        p.kind = top[i] > height[i] - 0.12f ? TUNNEL : height[i] - top[i] < 3.6f && wet[i] < 1.2f ? GROUND : wet[i] > 0.8f ? BRIDGE : VIADUCT;
    }
    // nothing that is only a few steps long
    auto tidy = [&](Kind kind, int shortest, bool allowTunnel){
        for (int i = 0; i < count;){
            int j = i;
            while (j < count && s.points[j].kind == s.points[i].kind) ++j;
            if (s.points[i].kind == kind && j - i < shortest && i > 0 && j < count){
                const Kind before = s.points[i - 1].kind, after = s.points[j].kind;
                const Kind other = before != TUNNEL || allowTunnel ? before : after;
                if (allowTunnel || other != TUNNEL) for (int k = i; k < j; ++k) s.points[k].kind = other;
            }
            i = j;
        }
    };
    tidy(GROUND, 6, true);
    for (int i = 0; i < count;){ // small ponds don't need a bridge of steel
        int j = i;
        while (j < count && s.points[j].kind == s.points[i].kind) ++j;
        if (s.points[i].kind == BRIDGE && j - i < 9) for (int k = i; k < j; ++k) s.points[k].kind = VIADUCT;
        i = j;
    }
    tidy(VIADUCT, 6, false);
    return s;
}

std::shared_ptr<const Stretch> Stretch::get(glm::ivec2 cell, float water){
    static Cache<std::shared_ptr<const Stretch>> cache;
    return cache.get(cell, [&]{ return std::make_shared<const Stretch>(build(cell, water)); });
}

std::vector<std::shared_ptr<const Stretch>> Stretch::around(glm::ivec2 cell, float margin, float water){
    std::vector<std::shared_ptr<const Stretch>> result;
    const vec2 lo = vec2(cell) * Village::CELL - margin, hi = lo + Village::CELL + 2.0f * margin;
    for (int j = cell.y - 1; j <= cell.y + 1; ++j){
        if (!isLine(j)) continue;
        for (int i = cell.x - 2; i <= cell.x + 1; ++i){
            auto s = get({i, j}, water);
            if (s->hi.x > lo.x && s->lo.x < hi.x && s->hi.y > lo.y && s->lo.y < hi.y) result.push_back(s);
        }
    }
    return result;
}

Stretch::Point Stretch::at(float distance) const{
    const float t = glm::clamp(distance / length, 0.0f, 1.0f) * (points.size() - 1);
    const size_t i = std::min((size_t)t, points.size() - 2);
    const Point &a = points[i], &b = points[i + 1];
    Point p = t - i < 0.5f ? a : b;
    p.position = glm::mix(a.position, b.position, t - i);
    p.along = glm::normalize(glm::mix(a.along, b.along, t - i));
    return p;
}

float Stretch::distanceToStation(glm::vec2 p) const{
    float closest = 1e9f;
    for (const Stop* stop : {&from, &to}){
        if (!stop->station) continue;
        const vec2 q = p - vec2(stop->position.x, stop->position.z);
        const vec2 out(std::fabs(glm::dot(q, stop->along)) - 36.0f, std::fabs(glm::dot(q, vec2(-stop->along.y, stop->along.x)) * stop->side - 3.4f) - 1.65f);
        closest = std::min(closest, glm::length(glm::max(out, 0.0f)));
    }
    return closest;
}

float Stretch::distanceTo(glm::vec2 p, float* above) const{
    const vec2 out = glm::max(glm::max(lo - p, p - hi), 0.0f);
    float closest = 1e9f;
    if (std::max(out.x, out.y) > 40.0f) return closest;
    for (const Point& q : points){
        if (!isOpen(q)) continue;
        const float d = glm::distance(vec2(q.position.x, q.position.z), p);
        if (d >= closest) continue;
        closest = d;
        if (above) *above = q.position.y - q.ground;
    }
    return closest;
}
