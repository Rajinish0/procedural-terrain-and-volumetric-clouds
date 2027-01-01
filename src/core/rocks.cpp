#include "rocks.h"
#include "circuit.h"
#include "homestead.h"
#include "track.h"
#include "endless_terrain.h"
#include "trees.h"
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <random>

std::vector<Boulders::Vertex> Boulders::build(int shape, int detail){
    std::mt19937 generator(31u + (unsigned)shape * 7u);
    auto random = [&](float from, float to){ return from + (to - from) * (float)(generator() >> 8) / 16777216.0f; };

    // the planes along which pieces broke off, in all directions
    const int PLANES = 13;
    glm::vec4 planes[PLANES];
    for (int i = 0; i < PLANES; ++i){
        const float y = 1.0f - 2.0f * (i + random(0.2f, 0.8f)) / PLANES, a = i * 2.39996f + random(-0.5f, 0.5f), r = std::sqrt(1.0f - y * y);
        planes[i] = glm::vec4(r * std::cos(a), y, r * std::sin(a), random(0.58f, 0.92f));
    }
    const glm::vec3 stretch(random(0.95f, 1.25f), random(0.66f, 0.85f), random(0.80f, 1.05f));
    auto surface = [&](glm::vec3 d){
        float r = 1.08f;
        for (const glm::vec4& p : planes){
            const float towards = glm::dot(d, glm::vec3(p));
            if (towards > 0.05f) r = std::min(r, p.w / towards);
        }
        const float dents = std::sin(d.x * 7.0f + shape) * std::sin(d.y * 8.0f + 1.3f * shape) * std::sin(d.z * 7.5f + 0.7f);
        return d * (r + 0.035f * dents) * stretch;
    };
    // the direction of the broken face there. At an edge it is between both, over a short distance
    auto facing = [&](glm::vec3 d){
        glm::vec3 sum = d * std::exp(-24.0f * 1.08f);
        for (const glm::vec4& p : planes){
            const float towards = glm::dot(d, glm::vec3(p));
            if (towards > 0.05f) sum += glm::vec3(p) * std::exp(-24.0f * p.w / towards);
        }
        return glm::normalize(sum);
    };

    // starts as an octahedron
    std::vector<glm::vec3> triangles;
    for (float x : {-1.0f, 1.0f}) for (float y : {-1.0f, 1.0f}) for (float z : {-1.0f, 1.0f}){
        const glm::vec3 a(x, 0, 0), b(0, y, 0), c(0, 0, z);
        if (x * y * z > 0.0f) triangles.insert(triangles.end(), {a, b, c});
        else                  triangles.insert(triangles.end(), {a, c, b});
    }
    for (int i = 0; i < detail; ++i){
        std::vector<glm::vec3> finer;
        finer.reserve(triangles.size() * 4);
        for (size_t k = 0; k < triangles.size(); k += 3){
            const glm::vec3 a = triangles[k], b = triangles[k + 1], c = triangles[k + 2];
            const glm::vec3 ab = glm::normalize(a + b), bc = glm::normalize(b + c), ca = glm::normalize(c + a);
            finer.insert(finer.end(), {a, ab, ca, ab, b, bc, ca, bc, c, ab, bc, ca});
        }
        triangles.swap(finer);
    }

    std::vector<Vertex> mesh;
    mesh.reserve(triangles.size());
    for (size_t i = 0; i < triangles.size(); i += 3){
        const glm::vec3 a = surface(triangles[i]), b = surface(triangles[i + 1]), c = surface(triangles[i + 2]);
        for (int k = 0; k < 3; ++k) mesh.push_back({k == 0 ? a : k == 1 ? b : c, glm::normalize(facing(triangles[i + k]) / stretch)});
    }
    return mesh;
}

Boulders Boulders::scatter(glm::ivec2 cell, float water, const Village& village){
    std::mt19937 generator((unsigned)cell.x * 49979687u ^ (unsigned)cell.y * 67867967u ^ 3u);
    auto random = [&](float from, float to){
        return from + (to - from) * (float)(generator() >> 8) / 16777216.0f; // the same with every compiler
    };
    const glm::vec2 corner = glm::vec2(cell) * Village::CELL;
    std::vector<Rock> found[TILES * TILES];

    const auto tracks = Stretch::around(cell, 8.0f, water);
    const auto circuit = Circuit::around(cell, 10.0f, water);

    // how deep they may lie in the water: boats must not run into them where they still float
    const float DEEPEST = Boat::DRAFT * 0.8f;
    auto put = [&](glm::vec2 p, float size, float sunk){
        const glm::vec2 local = p - corner;
        if (local.x < 0.0f || local.y < 0.0f || local.x >= Village::CELL || local.y >= Village::CELL) return;
        const float ground = Village::height(p);
        if (ground < water - DEEPEST) return;
        const float house = village.toHouse(p);
        if (circuit && circuit->distanceTo(p, 12.0f) < Circuit::HALF + 2.0f + size) return;
        if (!Homestead::isFree(p, size) || village.isRange(p, size) || house < size + 2.5f || (house < 60.0f && (village.isPath(p + size) || village.isPath(p - size) || village.isPath(p)))) return;
        if (std::any_of(tracks.begin(), tracks.end(), [&](const auto& track){ return track->distanceTo(p) < size + 3.2f || track->distanceToStation(p) < size + 0.5f; })) return;
        Rock rock;
        rock.position = glm::vec3(p.x, ground + size * (0.30f - sunk), p.y);
        rock.size = size;
        for (int i = 0; i < 4; ++i) rock.look[i] = (glm::u8)random(0.0f, 255.99f);
        Village::measureHorizons(rock.position + Y_AXIS * size, rock.horizons, 7.0f, 1.42f);
        const glm::ivec2 t = glm::min(glm::ivec2(local / Village::CELL * (float)TILES), TILES - 1);
        found[t.y * TILES + t.x].push_back(rock);
    };

    for (int i = 0; i < 7000; ++i){
        const glm::vec2 p = corner + glm::vec2(random(0.0f, Village::CELL), random(0.0f, Village::CELL));
        const float dice = random(0, 1), big = random(0, 1), sunk = random(0.0f, 0.35f);
        const float altitude = Village::height(p, 5) - water;
        if (altitude < -0.8f || altitude > 78.0f) continue;

        const float r = 2.0f;
        const glm::vec2 slope = glm::vec2(Village::height({p.x + r, p.y}, 5) - Village::height({p.x - r, p.y}, 5),
                                          Village::height({p.x, p.y + r}, 5) - Village::height({p.x, p.y - r}, 5)) / (2.0f * r);
        const float steep = glm::length(slope);
        if (steep > 0.85f) continue; // it would roll down
        const glm::vec2 uphill = slope / std::max(steep, 1e-3f);
        const float cliff = glm::smoothstep(9.0f, 16.0f, Village::height(p + uphill * 15.0f, 5) - water - altitude);

        // they lie in groups
        const float group = glm::smoothstep(0.35f, 0.85f, 0.5f + 0.25f * (std::sin(p.x * 0.071f + 1.3f * std::sin(p.y * 0.043f)) + std::sin(p.y * 0.083f + 1.7f * std::sin(p.x * 0.037f))));
        const float shore = altitude < 1.7f ? 1.0f : 0.0f, high = glm::smoothstep(34.0f, 50.0f, altitude);
        const float chance = std::max({0.004f, shore * (0.05f + 0.50f * group), cliff * (0.08f + 0.36f * group), high * (0.04f + 0.14f * group)});
        if (dice > chance) continue;

        const float most = shore > 0.0f ? 1.5f : cliff > 0.3f ? 3.0f : 2.2f;
        float size = 0.28f + (most - 0.28f) * big * big * big;
        if (altitude < 0.2f) size = std::min(size, 0.85f);
        put(p, size, sunk);
        // some smaller pieces around it
        for (int k = 0, n = (int)(size * 2.6f + random(0.0f, 1.0f)); k < n; ++k){
            const float a = random(0.0f, glm::two_pi<float>()), d = size * random(1.0f, 2.3f), piece = size * random(0.14f, 0.38f);
            if (piece > 0.10f) put(p + glm::vec2(std::cos(a), std::sin(a)) * d, piece, 0.1f);
        }
    }

    Boulders all;
    for (int i = 0; i < TILES * TILES; ++i){
        Tile& tile = all.tiles[i];
        tile.lo = glm::vec3(1e9f);
        tile.hi = glm::vec3(-1e9f);
        tile.first = (int)all.rocks.size();
        tile.count = (int)found[i].size();
        std::sort(found[i].begin(), found[i].end(), [](const Rock& a, const Rock& b){ return a.size > b.size; });
        for (const Rock& rock : found[i]){
            tile.lo = glm::min(tile.lo, rock.position - 1.4f * rock.size);
            tile.hi = glm::max(tile.hi, rock.position + 1.4f * rock.size);
            all.rocks.push_back(rock);
        }
    }
    return all;
}

// ---------------------------------------------------------------------------------------------

Rocks::~Rocks(){
    for (auto& [cell, entry] : entries) release(entry);
    if (meshBuffer) glDeleteBuffers(1, &meshBuffer);
}

void Rocks::release(Entry& entry){
    if (!entry.VAO) return;
    glDeleteVertexArrays(1, &entry.VAO);
    glDeleteBuffers(1, &entry.buffer);
    entry.VAO = 0;
}

void Rocks::createMeshes(){
    std::vector<Boulders::Vertex> all;
    for (int detail = 0; detail < DETAILS; ++detail){
        for (int shape = 0; shape < SHAPES; ++shape){
            const std::vector<Boulders::Vertex> mesh = Boulders::build(shape, detail + 1);
            first[detail][shape] = (int)all.size();
            count[detail] = (int)mesh.size();
            all.insert(all.end(), mesh.begin(), mesh.end());
        }
    }
    glGenBuffers(1, &meshBuffer);
    glBindBuffer(GL_ARRAY_BUFFER, meshBuffer);
    glBufferData(GL_ARRAY_BUFFER, all.size() * sizeof(Boulders::Vertex), all.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void Rocks::upload(Entry& entry){
    if (!meshBuffer) createMeshes();
    glGenVertexArrays(1, &entry.VAO);
    glGenBuffers(1, &entry.buffer);
    glBindVertexArray(entry.VAO);
    glBindBuffer(GL_ARRAY_BUFFER, meshBuffer);
    for (int i = 0; i < 2; ++i){
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i, 3, GL_FLOAT, GL_FALSE, sizeof(Boulders::Vertex), (void*)(i * sizeof(glm::vec3)));
    }
    glBindBuffer(GL_ARRAY_BUFFER, entry.buffer);
    glBufferData(GL_ARRAY_BUFFER, entry.boulders.rocks.size() * sizeof(Boulders::Rock), entry.boulders.rocks.data(), GL_STATIC_DRAW);
    auto attribute = [](int index, GLenum type, size_t offset){
        glEnableVertexAttribArray(index);
        glVertexAttribPointer(index, 4, type, GL_TRUE, sizeof(Boulders::Rock), (void*)offset);
        glVertexAttribDivisor(index, 1);
    };
    attribute(2, GL_FLOAT, offsetof(Boulders::Rock, position)); // and the size
    attribute(3, GL_UNSIGNED_BYTE, offsetof(Boulders::Rock, look));
    for (int i = 0; i < 3; ++i) attribute(4 + i, GL_UNSIGNED_BYTE, offsetof(Boulders::Rock, horizons) + 4 * i);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

bool Rocks::update(glm::vec3 position, const Villages& villages){
    camera = position;
    const glm::vec2 here(camera.x, camera.z);
    auto middle = [](Cell c){ return (glm::vec2(c.first, c.second) + 0.5f) * Village::CELL; };

    bool changed = enabled != wasEnabled;
    wasEnabled = enabled;
    for (auto it = pending.begin(); it != pending.end();){
        if (it->second.wait_for(std::chrono::seconds(0)) == std::future_status::ready){
            Entry& entry = entries[it->first];
            entry.boulders = it->second.get();
            if (!entry.boulders.rocks.empty()) upload(entry);
            changed |= glm::distance(middle(it->first), here) < 2.0f * Trees::SHADOW_RADIUS + Village::CELL * 0.75f;
            it = pending.erase(it);
        }
        else ++it;
    }

    // one at a time, the nearest missing one first
    waiting = false;
    if (pending.empty()){
        const int reach = (int)std::ceil(VIEW_DISTANCE / Village::CELL) + 1;
        const glm::ivec2 home(glm::floor(here / Village::CELL));
        float closest = VIEW_DISTANCE + Village::CELL * 0.72f;
        Cell next;
        const Village* village = nullptr;
        for (int i = -reach; i <= reach; ++i){
            for (int j = -reach; j <= reach; ++j){
                const Cell c(home.x + i, home.y + j);
                const float d = glm::distance(middle(c), here);
                if (d >= closest || entries.count(c)) continue;
                if (const Village* v = villages.find({c.first, c.second})){ closest = d; next = c; village = v; }
                else waiting = true;
            }
        }
        if (village) pending[next] = std::async(std::launch::async, [cell = glm::ivec2(next.first, next.second), water = waterHeight, v = *village]{
            return Boulders::scatter(cell, water, v);
        });
    }

    for (auto it = entries.begin(); it != entries.end();){
        if (glm::distance(middle(it->first), here) > 2.0f * VIEW_DISTANCE){
            release(it->second);
            it = entries.erase(it);
        }
        else ++it;
    }
    return changed;
}

// detail < 0: depends on the distance
void Rocks::drawTiles(const glm::mat4& viewProj, float furthest, int detail){
    if (!enabled) return;
    for (auto& [cell, entry] : entries){
        if (!entry.VAO) continue;
        bool bound = false;
        for (int i = 0; i < Boulders::TILES * Boulders::TILES; ++i){
            const Boulders::Tile& tile = entry.boulders.tiles[i];
            if (!tile.count) continue;
            const float distance = glm::distance(camera, glm::clamp(camera, tile.lo, tile.hi));
            if (distance > furthest || !boxInFrustum(viewProj, tile.lo, tile.hi)) continue;
            // the small ones can't be seen from far away
            const auto begin = entry.boulders.rocks.begin() + tile.first;
            const int visible = (int)(std::partition_point(begin, begin + tile.count, [&](const Boulders::Rock& r){ return r.size > distance * 0.0022f; }) - begin);
            if (!visible) continue;
            if (!bound) glBindVertexArray(entry.VAO);
            bound = true;
            const int d = detail >= 0 ? detail : distance < 25.0f ? 2 : distance < 150.0f ? 1 : 0;
            glDrawArraysInstancedBaseInstance(GL_TRIANGLES, first[d][i % SHAPES], count[d], visible, tile.first);
        }
    }
    glBindVertexArray(0);
}

void Rocks::drawShadows(const glm::mat4& viewProj){
    drawTiles(viewProj, 2.5f * Trees::SHADOW_RADIUS, 1);
}

void Rocks::draw(const glm::mat4& viewProj, bool reflected){
    drawTiles(viewProj, reflected ? REFLECTION_DISTANCE : VIEW_DISTANCE, reflected ? 0 : -1);
}

void Rocks::findBoulders(glm::vec2 p, float within, std::vector<Boat::Obstacle>& obstacles) const{
    if (!enabled) return;
    for (const auto& [cell, entry] : entries){
        for (const Boulders::Tile& tile : entry.boulders.tiles){
            if (p.x < tile.lo.x - within || p.x > tile.hi.x + within || p.y < tile.lo.z - within || p.y > tile.hi.z + within) continue;
            for (int i = tile.first; i < tile.first + tile.count; ++i){
                const Boulders::Rock& r = entry.boulders.rocks[i];
                if (r.size < 0.38f) break; // the big ones are first
                const glm::vec2 q(r.position.x, r.position.z);
                if (glm::distance(p, q) < within + r.size) obstacles.push_back({q, q, r.size * 0.85f});
            }
        }
    }
}
