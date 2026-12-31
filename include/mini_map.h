#ifndef MINI_MAP_H
#define MINI_MAP_H

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <future>
#include <memory>
#include <vector>
#include "shader.h"

/*
The round map in the corner. What is ahead of the camera is at the top. The land comes from the same
heights as the terrain: it is kept in a texture that repeats, and only the squares that come into reach
are calculated, in the background. Everything else is drawn on top of it as small shapes.
Positions on the map are in units of the screen, which is 600 of them high, from its middle and downwards.
*/
class MiniMap{
public:
    static constexpr float RADIUS = 66.0f;
    static constexpr float TEXEL = 4.0f;          // m
    static constexpr int TILE = 64, TILES = 8;    // texels of a square, squares in the texture
    static constexpr float FURTHEST = TEXEL * TILE * (TILES / 2 - 0.5f); // there is land that far around the player

    enum Icon {HORSE_HEAD = 4, SHIP = 5, HOUSE = 6, WRECK = 7, FLAG = 8};

    explicit MiniMap(float waterHeight) :waterHeight(waterHeight) {}
    ~MiniMap();
    MiniMap(const MiniMap&) = delete;
    MiniMap& operator=(const MiniMap&) = delete;

    // starts and collects the background work, call it once per frame
    void update(glm::vec2 player);
    bool busy() const { return pending.valid(); }

    // --- for every picture: first this one. ahead: direction of the camera, reach: m to the edge of the map
    void begin(glm::vec2 player, glm::vec2 ahead, float reach);
    // then the shapes, they lie on top of each other in this order. Sizes on the map
    void line(glm::vec2 a, glm::vec2 b, float width, glm::vec4 color);
    // sizes in m, but never smaller than that on the map
    void box(glm::vec2 p, glm::vec2 along, float length, float width, glm::vec4 color, float smallest);
    void dot(glm::vec2 p, float radius, glm::vec4 color);
    // from here on they are on top of the edge. What is further away stays there, when it is pinned
    void edge();
    void target(glm::vec2 p, float radius);
    void badge(glm::vec2 p, Icon icon, glm::vec3 back, glm::vec3 ink, bool pinned);
    void player(glm::vec2 direction);
    // pixel: how large one is on the map. The blending has to be on
    void draw(const glm::mat4& proj, glm::vec2 middle, float pixel, float night, float winter);

    glm::vec2 toMap(glm::vec2 world) const;
    bool isOn(glm::vec2 world, float margin = 0.0f) const { return glm::distance(world, center) < reach + margin; } // m

    // One square of the land: shore (0.5 is the waterline), height, forest, light on the slope. All zero: not known yet
    static std::vector<glm::u8vec4> survey(glm::ivec2 tile, float waterHeight);
    // the square of the world that belongs there while the player is at p
    static glm::ivec2 tileFor(glm::ivec2 slot, glm::vec2 p);

private:
    enum Shape {LAND, BOX, DISC, ARROW}; // and the icons
    struct Corner{ glm::vec2 at, local, size; glm::vec4 color; float shape, limit; };
    struct Slot{ glm::ivec2 tile = glm::ivec2(1 << 30); bool ready = false; };

    void add(glm::vec2 at, glm::vec2 up, glm::vec2 size, int shape, glm::vec4 color);
    void upload(glm::ivec2 slot, const std::vector<glm::u8vec4>& land);

    float waterHeight;
    Slot slots[TILES * TILES];
    std::future<std::vector<glm::u8vec4>> pending;
    int pendingSlot = 0;
    glm::ivec2 pendingTile = glm::ivec2(0);

    glm::vec2 center = glm::vec2(0.0f), up = glm::vec2(0.0f, -1.0f); // of the map, in the world
    float reach = 300.0f, limit = RADIUS;
    std::vector<Corner> corners;
    std::unique_ptr<Shader> shader;
    GLuint texture = 0, VAO = 0, buffer = 0;
};

#endif
