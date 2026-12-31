#include "mini_map.h"
#include "trees.h"
#include "villages.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>

namespace {
    constexpr int SIZE = MiniMap::TILE * MiniMap::TILES;
    constexpr float WORLD = SIZE * MiniMap::TEXEL; // m, then the texture repeats
    const glm::vec4 DARK(0.09f, 0.11f, 0.13f, 0.9f);

    glm::vec2 repeat(glm::vec2 p){ return p - glm::floor(p / WORLD) * WORLD; }
}

MiniMap::~MiniMap(){
    glDeleteTextures(1, &texture);
    glDeleteBuffers(1, &buffer);
    glDeleteVertexArrays(1, &VAO);
}

// ------------------------------------------------------------------------- the land

std::vector<glm::u8vec4> MiniMap::survey(glm::ivec2 tile, float water){
    const glm::vec2 corner = glm::vec2(tile) * (float)TILE * TEXEL;
    const int n = TILE + 2; // one more around it, for the slopes
    std::vector<float> heights(n * n);
    for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x)
        heights[y * n + x] = Village::height(corner + (glm::vec2(x, y) - 0.5f) * TEXEL, 6);

    auto byte = [](float v){ return (glm::u8)(glm::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
    const glm::vec3 light = glm::normalize(glm::vec3(-0.6f, 0.8f, -0.6f));
    std::vector<glm::u8vec4> land(TILE * TILE);
    for (int y = 0; y < TILE; ++y) for (int x = 0; x < TILE; ++x){
        const float* h = &heights[(y + 1) * n + x + 1];
        const float above = *h - water;
        const glm::vec3 normal = glm::normalize(glm::vec3(h[-1] - h[1], 2.0f * TEXEL, h[-n] - h[n]));
        const float wood = above > 0.8f ? Forest::density(corner + (glm::vec2(x, y) + 0.5f) * TEXEL, above) : 0.0f;
        land[y * TILE + x] = {byte(0.5f + above / 16.0f), byte(above / 128.0f), byte(wood),
                              std::max<glm::u8>(byte(0.5f * glm::dot(normal, light) / light.y), 1)};
    }
    return land;
}

glm::ivec2 MiniMap::tileFor(glm::ivec2 slot, glm::vec2 p){
    const glm::ivec2 first = glm::ivec2(glm::floor(p / ((float)TILE * TEXEL) + 0.5f)) - TILES / 2;
    return first + (((slot - first) % TILES) + TILES) % TILES;
}

void MiniMap::update(glm::vec2 p){
    auto placeOf = [](int i){ return glm::ivec2(i % TILES, i / TILES); };
    if (pending.valid() && pending.wait_for(std::chrono::seconds(0)) == std::future_status::ready){
        const std::vector<glm::u8vec4> land = pending.get();
        Slot& slot = slots[pendingSlot];
        if (slot.tile == pendingTile){ // the player may be somewhere else by now
            upload(placeOf(pendingSlot), land);
            slot.ready = true;
        }
    }

    float closest = 1e9f;
    int next = -1;
    for (int i = 0; i < TILES * TILES; ++i){
        const glm::ivec2 tile = tileFor(placeOf(i), p);
        Slot& slot = slots[i];
        if (slot.tile != tile){
            // what was there belongs to another place
            if (slot.ready || !texture) upload(placeOf(i), std::vector<glm::u8vec4>(TILE * TILE, glm::u8vec4(0)));
            slot = {tile, false};
        }
        const float d = glm::distance((glm::vec2(tile) + 0.5f) * (float)TILE * TEXEL, p);
        if (!slot.ready && d < closest){ closest = d; next = i; }
    }
    if (pending.valid() || next < 0) return;
    pendingSlot = next;
    pendingTile = slots[next].tile;
    pending = std::async(std::launch::async, survey, pendingTile, waterHeight);
}

void MiniMap::upload(glm::ivec2 slot, const std::vector<glm::u8vec4>& land){
    glActiveTexture(GL_TEXTURE0);
    if (!texture){
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        const std::vector<glm::u8vec4> nothing(SIZE * SIZE, glm::u8vec4(0));
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, SIZE, SIZE, 0, GL_RGBA, GL_UNSIGNED_BYTE, nothing.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    }
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexSubImage2D(GL_TEXTURE_2D, 0, slot.x * TILE, slot.y * TILE, TILE, TILE, GL_RGBA, GL_UNSIGNED_BYTE, land.data());
}

// ------------------------------------------------------------------------- the shapes

glm::vec2 MiniMap::toMap(glm::vec2 world) const{
    const glm::vec2 d = (world - center) * (RADIUS / reach);
    return {glm::dot(d, glm::vec2(-up.y, up.x)), -glm::dot(d, up)};
}

// up: where the upper side of the shape looks on the map. size: half of it
void MiniMap::add(glm::vec2 at, glm::vec2 up, glm::vec2 size, int shape, glm::vec4 color){
    const glm::vec2 right(-up.y, up.x), larger = size + 1.5f; // room for a smooth edge
    if (glm::length(at) > limit + glm::length(larger)) return;
    Corner c[4];
    for (int i = 0; i < 4; ++i){
        const glm::vec2 local = larger * glm::vec2(i & 1 ? 1.0f : -1.0f, i & 2 ? 1.0f : -1.0f);
        c[i] = {at + right * local.x - up * local.y, local, size, color, (float)shape, limit};
    }
    for (int i : {0, 1, 2, 2, 1, 3}) corners.push_back(c[i]);
}

void MiniMap::begin(glm::vec2 player, glm::vec2 ahead, float reach){
    center = player;
    if (glm::length(ahead) > 1e-3f) up = glm::normalize(ahead);
    this->reach = std::min(reach, FURTHEST);
    corners.clear();
    limit = RADIUS;
    add(glm::vec2(0.0f), {0.0f, -1.0f}, glm::vec2(RADIUS), LAND, glm::vec4(1.0f));
}

void MiniMap::line(glm::vec2 a, glm::vec2 b, float width, glm::vec4 color){
    const glm::vec2 p = toMap(a), q = toMap(b);
    const float length = glm::distance(p, q);
    if (length > 1e-3f) add(0.5f * (p + q), (q - p) / length, {0.5f * width, 0.5f * (length + width)}, BOX, color);
}

void MiniMap::box(glm::vec2 p, glm::vec2 along, float length, float width, glm::vec4 color, float smallest){
    const glm::vec2 direction = glm::normalize(toMap(center + along));
    add(toMap(p), direction, 0.5f * glm::max(glm::vec2(width, length) * RADIUS / reach, smallest), BOX, color);
}

void MiniMap::dot(glm::vec2 p, float radius, glm::vec4 color){
    add(toMap(p), {0.0f, -1.0f}, glm::vec2(radius), DISC, color);
}

void MiniMap::edge(){
    limit = 1e6f;
    // an upright N in the north, in a quiet color: it is not a place to go to
    const glm::vec2 north = RADIUS * glm::normalize(toMap(center + glm::vec2(0.0f, -1.0f)));
    add(north, {0.0f, -1.0f}, glm::vec2(6.4f), DISC, DARK);
    const auto stroke = [&](glm::vec2 a, glm::vec2 b){
        add(north + 0.5f * (a + b), glm::normalize(b - a), {0.6f, 0.5f * glm::distance(a, b)}, BOX, {0.86f, 0.87f, 0.85f, 1.0f});
    };
    stroke({-2.0f, 3.1f}, {-2.0f, -3.1f});
    stroke({2.0f, 3.1f}, {2.0f, -3.1f});
    stroke({-2.0f, -2.6f}, {2.0f, 2.6f});
}

void MiniMap::target(glm::vec2 p, float radius){
    glm::vec2 at = toMap(p);
    if (glm::length(at) > RADIUS) at *= RADIUS / glm::length(at);
    add(at, {0.0f, -1.0f}, glm::vec2(radius + 1.4f), DISC, DARK);
    add(at, {0.0f, -1.0f}, glm::vec2(radius), DISC, {1.0f, 0.80f, 0.25f, 1.0f});
}

void MiniMap::badge(glm::vec2 p, Icon icon, glm::vec3 back, glm::vec3 ink, bool pinned){
    glm::vec2 at = toMap(p);
    const float far = glm::length(at);
    if (far > RADIUS){
        if (!pinned) return;
        at *= RADIUS / far;
    }
    const float size = far > RADIUS ? 6.0f : 7.5f;
    add(at, {0.0f, -1.0f}, glm::vec2(size + 1.0f), DISC, DARK);
    add(at, {0.0f, -1.0f}, glm::vec2(size), DISC, glm::vec4(back, 1.0f));
    add(at, {0.0f, -1.0f}, glm::vec2(size * 0.72f), icon, glm::vec4(ink, 1.0f));
}

void MiniMap::player(glm::vec2 direction){
    const glm::vec2 d = toMap(center + direction);
    if (glm::length(d) < 1e-4f) return;
    add(glm::vec2(0.0f), glm::normalize(d), glm::vec2(7.0f, 8.6f), ARROW, DARK);
    add(glm::vec2(0.0f), glm::normalize(d), glm::vec2(5.0f, 6.4f), ARROW, glm::vec4(1.0f));
}

void MiniMap::draw(const glm::mat4& proj, glm::vec2 middle, float pixel, float night, float winter){
    if (!shader) shader = std::make_unique<Shader>("shaders/map_v.glsl", "shaders/map_f.glsl");
    if (!VAO){
        glGenVertexArrays(1, &VAO);
        glGenBuffers(1, &buffer);
        glBindVertexArray(VAO);
        glBindBuffer(GL_ARRAY_BUFFER, buffer);
        const int counts[] = {2, 2, 2, 4, 1, 1};
        const size_t offsets[] = {offsetof(Corner, at), offsetof(Corner, local), offsetof(Corner, size), offsetof(Corner, color), offsetof(Corner, shape), offsetof(Corner, limit)};
        for (int i = 0; i < 6; ++i){
            glEnableVertexAttribArray(i);
            glVertexAttribPointer(i, counts[i], GL_FLOAT, GL_FALSE, sizeof(Corner), (void*)offsets[i]);
        }
    }
    shader->use();
    shader->setMatrix("proj", proj);
    shader->setVec2("middle", middle);
    shader->setVec2("center", repeat(center) / WORLD); // the numbers stay small far away from the start
    shader->setVec2("up", up * (reach / RADIUS / WORLD));
    shader->setFloat("radius", RADIUS);
    shader->setFloat("pixel", pixel);
    shader->setFloat("night", night);
    shader->setFloat("winter", winter);
    shader->setInt("land", 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture);
    glBindVertexArray(VAO);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    glBufferData(GL_ARRAY_BUFFER, corners.size() * sizeof(Corner), corners.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)corners.size());
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}
