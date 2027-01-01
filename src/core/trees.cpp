#include "trees.h"
#include "circuit.h"
#include "homestead.h"
#include "track.h"
#include "endless_terrain.h"
#include "funcs.h"
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <random>

namespace {
    constexpr int SHADOW_RESOLUTION = 2048;
    constexpr int SHADOW_UNIT = 6; // texture unit
    constexpr float SPACING = 2.7f;

    // the red channel of the noise texture of the terrain, with the same filter as on the GPU
    float noiseAt(glm::vec2 uv){
        constexpr int SIZE = 256;
        static const std::vector<glm::u8vec4> noise = funcs::genNoise(SIZE);
        const glm::vec2 p = uv * (float)SIZE - 0.5f, base = glm::floor(p), f = p - base;
        const int x = (int)base.x, y = (int)base.y;
        auto texel = [&](int x, int y){ return noise[(y & (SIZE - 1)) * SIZE + (x & (SIZE - 1))].r / 255.0f; };
        return glm::mix(glm::mix(texel(x, y), texel(x + 1, y), f.x), glm::mix(texel(x, y + 1), texel(x + 1, y + 1), f.x), f.y);
    }

}

float Forest::density(glm::vec2 p, float altitude){
    const float large = noiseAt(p / 310.0f), medium = noiseAt(glm::vec2(p.y, p.x) / 71.0f), fine = noiseAt(p / 13.0f);
    const float breakup = (medium - 0.5f) * 0.7f + (fine - 0.5f) * 0.35f;
    return glm::smoothstep(0.44f, 0.54f, large + breakup * 0.40f) * glm::smoothstep(52.0f, 28.0f, altitude);
}

Forest Forest::plant(glm::ivec2 cell, float water, const Village& village){
    std::mt19937 generator((unsigned)cell.x * 83492791u ^ (unsigned)cell.y * 29986577u ^ 11u);
    auto random = [&](float from, float to){
        return from + (to - from) * (float)(generator() >> 8) / 16777216.0f; // the same with every compiler
    };
    auto byte = [](float v){ return (glm::u8)(glm::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
    const glm::vec2 corner = glm::vec2(cell) * Village::CELL;

    // which trees are close is looked up in a grid
    const int n = (int)std::ceil(Village::CELL / SPACING);
    std::vector<glm::vec2> grid(n * n, glm::vec2(1e9f));

    std::vector<Tree> found[TILES * TILES][KINDS], roomy[TILES * TILES][KINDS];
    std::vector<glm::vec2> apart; // where the roomy ones are
    const auto tracks = Stretch::around(cell, 8.0f, water);
    const auto circuit = Circuit::around(cell, 10.0f, water);
    for (int i = 0; i < 20000; ++i){
        const glm::vec2 local(random(0.0f, Village::CELL), random(0.0f, Village::CELL));
        const float dice = random(0, 1), size = random(0, 1), other = random(0, 1), color = random(0, 1), turn = random(0, 1);
        const glm::vec2 p = corner + local;

        // the cheap checks first
        const float altitude = Village::height(p, 5) - water;
        if (altitude < 2.0f || altitude > 48.0f) continue;
        const float house = village.toHouse(p);
        const float wood = density(p, altitude);
        float chance = glm::mix(0.016f, 0.80f, wood);
        if (house < 13.0f) chance = 0.022f; // gardens
        if (dice > chance || house < 2.2f || village.isPath(p)) continue;

        const glm::ivec2 g(glm::min(local / SPACING, (float)n - 1.0f));
        bool free = true;
        for (int y = std::max(g.y - 1, 0); y <= std::min(g.y + 1, n - 1); ++y)
            for (int x = std::max(g.x - 1, 0); x <= std::min(g.x + 1, n - 1); ++x)
                free = free && glm::distance(grid[y * n + x], local) > SPACING;
        if (!free) continue;

        const float r = 1.5f;
        const glm::vec2 slope = glm::vec2(Village::height({p.x + r, p.y}, 6) - Village::height({p.x - r, p.y}, 6),
                                          Village::height({p.x, p.y + r}, 6) - Village::height({p.x, p.y - r}, 6)) / (2.0f * r);
        const float steep = glm::length(slope);
        const float ground = Village::height(p);
        if (steep > 0.95f || ground < water + 2.0f) continue;

        // birches like the shore and the light, spruces the middle of the forest and the heights
        const float taste = noiseAt(p / 170.0f + 0.37f) * 1.1f - 0.05f + altitude * 0.012f + (wood - 0.6f) * 0.35f;
        const Kind kind = house > 13.0f && other < glm::smoothstep(0.30f, 0.75f, taste) ? SPRUCE : BIRCH;

        Tree tree;
        const float cold = 1.0f - 0.45f * glm::smoothstep(20.0f, 46.0f, altitude);
        tree.height = (kind == SPRUCE ? glm::mix(5.0f, 9.6f, size * size * 0.6f + size * 0.4f) : glm::mix(3.8f, 7.2f, size)) * cold;
        if (house < 13.0f) tree.height *= 0.8f;
        // the roots of the lower side are in the ground too
        tree.position = glm::vec3(p.x, ground - 0.12f - 0.18f * steep, p.y);
        tree.look = glm::u8vec4(byte(kind == SPRUCE ? 0.21f + 0.09f * other : 0.30f + 0.09f * turn), byte(color), byte(turn), byte(random(0, 1)));
        Village::measureHorizons(tree.position + Y_AXIS * tree.height * 0.6f, tree.horizons, 7.0f, 1.42f);

        // nothing grows on the railway, the race track and the pasture, or into it
        bool cut = !Homestead::isFree(p, 0.35f * tree.height) || village.isRange(p, 0.22f * tree.height) || (circuit && circuit->distanceTo(p, 12.0f) < Circuit::HALF + 1.6f + 0.25f * tree.height);
        for (const auto& track : tracks){
            float above = 0.0f;
            const float d = track->distanceTo(p, &above);
            cut = cut || track->distanceToStation(p) < 0.8f + 0.17f * tree.height;
            cut = cut || d < (above > tree.height + 1.5f ? 3.4f : 3.6f + 0.25f * tree.height);
        }
        if (cut) continue;

        grid[g.y * n + g.x] = local;
        const glm::ivec2 t = glm::min(glm::ivec2(local / Village::CELL * (float)TILES), TILES - 1);
        const bool room = std::none_of(apart.begin(), apart.end(), [&](glm::vec2 q){ return glm::distance(q, local) < ROOM; });
        if (room) apart.push_back(local);
        (room ? roomy : found)[t.y * TILES + t.x][kind].push_back(tree);
    }

    Forest forest;
    for (int i = 0; i < TILES * TILES; ++i){
        Tile& tile = forest.tiles[i];
        tile.lo = glm::vec3(1e9f);
        tile.hi = glm::vec3(-1e9f);
        for (int kind = 0; kind < KINDS; ++kind){
            tile.first[kind] = (int)forest.trees.size();
            tile.open[kind] = (int)roomy[i][kind].size();
            std::vector<Tree>& all = roomy[i][kind];
            all.insert(all.end(), found[i][kind].begin(), found[i][kind].end());
            tile.count[kind] = (int)all.size();
            for (const Tree& tree : all){
                const float r = tree.height * 0.5f;
                tile.lo = glm::min(tile.lo, tree.position - glm::vec3(r, 0.0f, r));
                tile.hi = glm::max(tile.hi, tree.position + glm::vec3(r, tree.height, r));
                forest.trees.push_back(tree);
            }
        }
    }
    return forest;
}

// ---------------------------------------------------------------------------------------------

Trees::~Trees(){
    for (auto& [cell, entry] : entries) release(entry);
    if (closeVAO) glDeleteVertexArrays(1, &closeVAO);
    if (closeBuffer) glDeleteBuffers(1, &closeBuffer);
    if (!shadowTexture) return;
    glDeleteTextures(1, &shadowTexture);
    glDeleteFramebuffers(1, &shadowFBO);
}

void Trees::release(Entry& entry){
    if (!entry.VAO) return;
    glDeleteVertexArrays(1, &entry.VAO);
    glDeleteBuffers(1, &entry.buffer);
    entry.VAO = 0;
}

void Trees::update(glm::vec3 position, const Villages& villages){
    camera = position;
    const glm::vec2 here(camera.x, camera.z);
    auto middle = [](Cell c){ return (glm::vec2(c.first, c.second) + 0.5f) * Village::CELL; };

    for (auto it = pending.begin(); it != pending.end();){
        if (it->second.wait_for(std::chrono::seconds(0)) == std::future_status::ready){
            entries[it->first].forest = it->second.get();
            it = pending.erase(it);
        }
        else ++it;
    }

    // the nearest missing one first
    waiting = false;
    const int reach = (int)std::ceil(VIEW_DISTANCE / Village::CELL) + 1;
    const glm::ivec2 home(glm::floor(here / Village::CELL));
    while (pending.size() < 2){
        float closest = VIEW_DISTANCE + Village::CELL * 0.72f;
        Cell next;
        const Village* village = nullptr;
        for (int i = -reach; i <= reach; ++i){
            for (int j = -reach; j <= reach; ++j){
                const Cell c(home.x + i, home.y + j);
                const float d = glm::distance(middle(c), here);
                if (d >= closest || entries.count(c) || pending.count(c)) continue;
                if (const Village* v = villages.find({c.first, c.second})){ closest = d; next = c; village = v; }
                else waiting = true;
            }
        }
        if (!village) break;
        pending[next] = std::async(std::launch::async, [cell = glm::ivec2(next.first, next.second), water = waterHeight, v = *village]{
            return Forest::plant(cell, water, v);
        });
    }

    for (auto it = entries.begin(); it != entries.end();){
        if (glm::distance(middle(it->first), here) > 2.0f * VIEW_DISTANCE){
            release(it->second);
            it = entries.erase(it);
        }
        else ++it;
    }
}

void Trees::createShadowMap(){
    glActiveTexture(GL_TEXTURE0 + SHADOW_UNIT);
    glGenTextures(1, &shadowTexture);
    glBindTexture(GL_TEXTURE_2D, shadowTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT16, SHADOW_RESOLUTION, SHADOW_RESOLUTION, 0, GL_DEPTH_COMPONENT, GL_FLOAT, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glActiveTexture(GL_TEXTURE0);

    glGenFramebuffers(1, &shadowFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, shadowFBO);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, shadowTexture, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        std::cerr << "ERROR::FRAMEBUFFER:: Tree shadow framebuffer is not complete!" << std::endl;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

// of the bound buffer
void Trees::instanceAttributes(){
    auto attribute = [](int index, GLenum type, size_t offset){
        glEnableVertexAttribArray(index);
        glVertexAttribPointer(index, 4, type, GL_TRUE, sizeof(Forest::Tree), (void*)offset);
        glVertexAttribDivisor(index, 1);
    };
    attribute(2, GL_FLOAT, offsetof(Forest::Tree, position)); // and the height
    attribute(3, GL_UNSIGNED_BYTE, offsetof(Forest::Tree, look));
    for (int i = 0; i < 3; ++i) attribute(4 + i, GL_UNSIGNED_BYTE, offsetof(Forest::Tree, horizons) + 4 * i);
}

void Trees::upload(Entry& entry){
    glGenVertexArrays(1, &entry.VAO);
    glGenBuffers(1, &entry.buffer);
    glBindVertexArray(entry.VAO);
    models.bindAttributes();
    glBindBuffer(GL_ARRAY_BUFFER, entry.buffer);
    glBufferData(GL_ARRAY_BUFFER, entry.forest.trees.size() * sizeof(Forest::Tree), entry.forest.trees.data(), GL_STATIC_DRAW);
    instanceAttributes();
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void Trees::drawShadows(Shader& shader, glm::vec3 viewDirection, glm::vec3 lightDirection, bool changed,
                        const std::function<void(const glm::mat4&)>& drawOthers){
    if (!models.isReady()){
        models.create();
        createShadowMap();
        glGenVertexArrays(1, &closeVAO);
        glGenBuffers(1, &closeBuffer);
        glBindVertexArray(closeVAO);
        models.bindAttributes();
        glBindBuffer(GL_ARRAY_BUFFER, closeBuffer);
        instanceAttributes();
        glBindVertexArray(0);
        shader.use();
    }
    for (auto& [cell, entry] : entries){
        if (entry.VAO || entry.forest.trees.empty()) continue;
        upload(entry);
        const glm::vec2 middle = (glm::vec2(cell.first, cell.second) + 0.5f) * Village::CELL;
        changed |= glm::distance(middle, glm::vec2(shadowCenter.x, shadowCenter.z)) < SHADOW_RADIUS + Village::CELL * 0.75f;
        break; // one per frame is enough
    }
    changed |= enabled != wasEnabled || open != wasOpen || isBare() != wasBare;
    wasEnabled = enabled;
    wasOpen = open;
    wasBare = isBare();

    // most of it lies in front of the camera
    const glm::vec2 ahead(viewDirection.x, viewDirection.z);
    const glm::vec2 wanted = glm::vec2(camera.x, camera.z) + ahead / std::max(glm::length(ahead), 0.01f) * SHADOW_RADIUS * 0.72f;
    if (!changed && glm::distance(wanted, glm::vec2(shadowCenter.x, shadowCenter.z)) < 22.0f
        && glm::distance(shadowLight, lightDirection) < 0.0022f) return;
    shadowCenter = glm::vec3(wanted.x, waterHeight + 10.0f, wanted.y);
    shadowLight = lightDirection;

    // it moves in steps of whole texels, otherwise the edges of the shadows would flicker
    const float r = SHADOW_RADIUS, texel = 2.0f * r / SHADOW_RESOLUTION;
    const glm::mat4 view = glm::lookAt(glm::vec3(0.0f), -lightDirection, Y_AXIS);
    glm::vec3 c = glm::vec3(view * glm::vec4(shadowCenter, 1.0f));
    c.x = std::floor(c.x / texel) * texel;
    c.y = std::floor(c.y / texel) * texel;
    shadowMatrix = glm::ortho(c.x - r, c.x + r, c.y - r, c.y + r, -c.z - 1.5f * r, -c.z + 1.5f * r) * view;

    GLint viewport[4];
    glGetIntegerv(GL_VIEWPORT, viewport);
    glViewport(0, 0, SHADOW_RESOLUTION, SHADOW_RESOLUTION);
    glBindFramebuffer(GL_FRAMEBUFFER, shadowFBO);
    glDisable(GL_CLIP_DISTANCE0);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.5f, 3.0f);
    glClear(GL_DEPTH_BUFFER_BIT);
    shader.setMatrix("view", glm::mat4(1.0f));
    shader.setMatrix("proj", shadowMatrix);
    shader.setVec3("thinning", glm::vec3(0.0f));
    shader.setVec2("change", glm::vec2(0.0f));
    shader.setBool("picture", true);
    shader.setBool("fromSun", true);
    models.bind(shader);
    for (auto& [cell, entry] : entries){
        if (!entry.VAO || !enabled) continue;
        glBindVertexArray(entry.VAO);
        for (const Forest::Tile& tile : entry.forest.tiles)
            for (int kind = 0; kind < Forest::KINDS; ++kind)
                if (countOf(tile, kind) && boxInFrustum(shadowMatrix, tile.lo, tile.hi)){
                    shader.setInt("kind", modelOf(kind));
                    glDrawArraysInstancedBaseInstance(GL_TRIANGLES, models.getPictureFirst(), 6, countOf(tile, kind), tile.first[kind]);
                }
    }
    glBindVertexArray(0);
    drawOthers(shadowMatrix);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
}

void Trees::bind(Shader& shader, bool reflected) const{
    glActiveTexture(GL_TEXTURE0 + SHADOW_UNIT);
    glBindTexture(GL_TEXTURE_2D, shadowTexture);
    glActiveTexture(GL_TEXTURE0);
    shader.setInt("treeShadows", SHADOW_UNIT);
    shader.setMatrix("treeShadowMat", shadowMatrix);
    shader.setVec4("treeShadowArea", glm::vec4(shadowCenter, !reflected ? SHADOW_RADIUS : 0.0f));
}

void Trees::draw(Shader& shader, const glm::mat4& viewProj, bool reflected){
    if (!enabled) return;
    const float furthest = reflected ? REFLECTION_DISTANCE : VIEW_DISTANCE;
    // how much of the forest is left, tree_v.glsl does the same for every single tree
    const glm::vec3 thinning = reflected ? glm::vec3(120.0f, REFLECTION_DISTANCE, 0.0f) : glm::vec3(FULL_DISTANCE, VIEW_DISTANCE, 0.22f);
    auto left = [&](float distance){
        return 1.0f - (1.0f - thinning.z) * glm::clamp((distance - thinning.x) / (thinning.y - thinning.x), 0.0f, 1.0f);
    };
    models.bind(shader);
    shader.setVec2("change", glm::vec2(reflected ? 0.0f : DETAIL_DISTANCE - 12.0f, reflected ? 0.0f : DETAIL_DISTANCE));
    if (!reflected) drawModels(shader, viewProj); // they hide some of the others
    shader.setVec3("thinning", thinning);
    shader.setBool("picture", true);

    for (auto& [cell, entry] : entries){
        if (!entry.VAO) continue;
        bool bound = false;
        for (const Forest::Tile& tile : entry.forest.tiles){
            if (tile.count[0] + tile.count[1] == 0) continue;
            const float distance = glm::distance(camera, glm::clamp(camera, tile.lo, tile.hi));
            if (distance > furthest || !boxInFrustum(viewProj, tile.lo, tile.hi)) continue;
            if (!bound) glBindVertexArray(entry.VAO);
            bound = true;
            for (int kind = 0; kind < Forest::KINDS; ++kind){
                const int count = std::min((int)std::ceil(tile.count[kind] * left(distance)), countOf(tile, kind));
                if (!count) continue;
                shader.setInt("kind", modelOf(kind));
                shader.setFloat("total", (float)tile.count[kind]);
                glDrawArraysInstancedBaseInstance(GL_TRIANGLES, models.getPictureFirst(), 6, count, tile.first[kind]);
            }
        }
    }
    glBindVertexArray(0);
}

void Trees::drawModels(Shader& shader, const glm::mat4& viewProj){
    std::vector<Forest::Tree> close[Forest::KINDS];
    for (const auto& [cell, entry] : entries){
        if (!entry.VAO) continue;
        for (const Forest::Tile& tile : entry.forest.tiles){
            if (glm::distance(camera, glm::clamp(camera, tile.lo, tile.hi)) > DETAIL_DISTANCE || !boxInFrustum(viewProj, tile.lo, tile.hi)) continue;
            for (int kind = 0; kind < Forest::KINDS; ++kind)
                for (int i = 0; i < countOf(tile, kind); ++i){
                    const Forest::Tree& tree = entry.forest.trees[tile.first[kind] + i];
                    if (glm::distance(camera, tree.position) > DETAIL_DISTANCE) continue;
                    const glm::vec3 r(tree.height * 0.5f, 0.0f, tree.height * 0.5f);
                    if (boxInFrustum(viewProj, tree.position - r, tree.position + r + Y_AXIS * tree.height)) close[kind].push_back(tree);
                }
        }
    }
    const size_t spruces = close[0].size(), all = spruces + close[1].size();
    if (!all) return;
    glBindVertexArray(closeVAO);
    glBindBuffer(GL_ARRAY_BUFFER, closeBuffer);
    glBufferData(GL_ARRAY_BUFFER, all * sizeof(Forest::Tree), NULL, GL_STREAM_DRAW);
    glBufferSubData(GL_ARRAY_BUFFER, 0, spruces * sizeof(Forest::Tree), close[0].data());
    glBufferSubData(GL_ARRAY_BUFFER, spruces * sizeof(Forest::Tree), close[1].size() * sizeof(Forest::Tree), close[1].data());
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    shader.setVec3("thinning", glm::vec3(0.0f));
    shader.setBool("picture", false);
    for (int kind = 0; kind < Forest::KINDS; ++kind){
        if (close[kind].empty()) continue;
        shader.setInt("kind", modelOf(kind));
        glDrawArraysInstancedBaseInstance(GL_TRIANGLES, models.getFirst(modelOf(kind)), models.getCount(modelOf(kind)), (GLsizei)close[kind].size(), kind ? (GLuint)spruces : 0);
    }
}

void Trees::findTrunks(glm::vec2 p, float within, std::vector<Boat::Obstacle>& obstacles) const{
    if (!enabled) return;
    for (const auto& [cell, entry] : entries){
        for (const Forest::Tile& tile : entry.forest.tiles){
            if (p.x < tile.lo.x - within || p.x > tile.hi.x + within || p.y < tile.lo.z - within || p.y > tile.hi.z + within) continue;
            for (int kind = 0; kind < Forest::KINDS; ++kind){
                for (int i = tile.first[kind]; i < tile.first[kind] + countOf(tile, kind); ++i){
                    const Forest::Tree& t = entry.forest.trees[i];
                    const glm::vec2 q(t.position.x, t.position.z);
                    if (glm::distance(p, q) < within) obstacles.push_back({q, q, 0.10f + 0.022f * t.height});
                }
            }
        }
    }
}
