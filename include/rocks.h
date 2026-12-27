#ifndef ROCKS_H
#define ROCKS_H

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <future>
#include <map>
#include <utility>
#include <vector>
#include "shader.h"
#include "villages.h"

/*
The boulders of one village cell. They lie on the shores, where they fell off the cliffs, and in the
mountains. Everything only depends on the cell.
*/
struct Boulders{
    static constexpr int TILES = 4; // a cell has TILES * TILES tiles that are drawn separately

    // what the vertex shader gets for every rock
    struct Rock{
        glm::vec3 position;      // the middle
        float size;              // about its radius
        glm::u8vec4 look;        // turned around the three axes, seed
        glm::u8vec4 horizons[3]; // height of the mountains around, see SunPath::HORIZONS
    };

    struct Tile{
        glm::vec3 lo, hi;
        int first = 0, count = 0; // the big ones first
    };

    std::vector<Rock> rocks;
    Tile tiles[TILES * TILES];

    static Boulders scatter(glm::ivec2 cell, float waterHeight, const Village& village);

    struct Vertex{ glm::vec3 position, normal; };

    // A stone with a radius of about 1: a ball with pieces broken off. The triangles, detail times
    // divided in four
    static std::vector<Vertex> build(int shape, int detail);
};

class Rocks{
public:
    static constexpr float VIEW_DISTANCE       = 620.0f;
    static constexpr float REFLECTION_DISTANCE = 220.0f;
    static constexpr int SHAPES = 4, DETAILS = 3;

    explicit Rocks(float waterHeight) :waterHeight(waterHeight) {}
    ~Rocks();
    Rocks(const Rocks&) = delete;
    Rocks& operator=(const Rocks&) = delete;

    // Starts and collects the background work, call it once per frame after the one of the villages.
    // True when there are new ones, then the shadows have to be drawn again
    bool update(glm::vec3 camera, const Villages& villages);

    // the shaders have to be in use, with their matrices set
    void drawShadows(const glm::mat4& viewProj);
    void draw(const glm::mat4& viewProj, bool reflected = false);

    // the boulders around that point that are too large to step over
    void findBoulders(glm::vec2 p, float within, std::vector<Boat::Obstacle>& obstacles) const;

    bool busy() const { return !pending.empty() || waiting; }

    bool enabled = true;

private:
    struct Entry{
        Boulders boulders;
        GLuint VAO = 0, buffer = 0;
    };
    using Cell = std::pair<int, int>;

    void createMeshes();
    void upload(Entry& entry);
    void release(Entry& entry);
    void drawTiles(const glm::mat4& viewProj, float furthest, int detail);

    float waterHeight;
    glm::vec3 camera = glm::vec3(0.0f);
    std::map<Cell, Entry> entries;
    std::map<Cell, std::future<Boulders>> pending;
    bool wasEnabled = true;
    bool waiting = true; // for a village, no rock may lie in a house

    GLuint meshBuffer = 0;
    int first[DETAILS][SHAPES] = {}, count[DETAILS] = {};
};

#endif
