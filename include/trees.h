#ifndef TREES_H
#define TREES_H

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <functional>
#include <future>
#include <map>
#include <utility>
#include <vector>
#include "shader.h"
#include "tree_models.h"
#include "villages.h"

/*
The trees of one village cell. They grow where terrain.glsl paints the ground as forest, a few stand
on the meadows and between the houses. Everything only depends on the cell.
*/
struct Forest{
    enum Kind {SPRUCE, BIRCH, KINDS};
    static constexpr float ROOM = 7.0f; // between the trees of an open forest, enough for a horse
    static constexpr int TILES = 3; // a cell has TILES * TILES tiles that are drawn separately

    // what the vertex shader gets for every tree
    struct Tree{
        glm::vec3 position;
        float height;
        glm::u8vec4 look;        // width of the crown / height, color, turned around, seed
        glm::u8vec4 horizons[3]; // height of the mountains around, see SunPath::HORIZONS
    };

    struct Tile{
        glm::vec3 lo, hi;
        int first[KINDS] = {}, count[KINDS] = {}; // in random order, so the first half is a thinner forest,
        int open[KINDS] = {};                     // but these come first: they have ROOM around them
    };

    std::vector<Tree> trees;
    Tile tiles[TILES * TILES];

    static Forest plant(glm::ivec2 cell, float waterHeight, const Village& village);

    // 0..1, how much of the ground is painted as forest, the same as in terrain.glsl
    static float density(glm::vec2 world, float altitude);
};

class Trees{
public:
    static constexpr float DETAIL_DISTANCE     = 52.0f;  // only pictures of trees further away, see TreeModels
    static constexpr float FULL_DISTANCE       = 260.0f; // from here on there are fewer and fewer
    static constexpr float VIEW_DISTANCE       = 860.0f;
    static constexpr float REFLECTION_DISTANCE = 380.0f;
    static constexpr float SHADOW_RADIUS       = 210.0f;

    explicit Trees(float waterHeight) :waterHeight(waterHeight) {}
    ~Trees();
    Trees(const Trees&) = delete;
    Trees& operator=(const Trees&) = delete;

    // starts and collects the background work, call it once per frame after the one of the villages
    void update(glm::vec3 camera, const Villages& villages);

    // The shadow map around the camera, it is only rendered again when it has to change.
    // drawOthers adds what else casts shadows there, changed tells that this looks different now.
    // The shader has to be in use
    void drawShadows(Shader& shader, glm::vec3 viewDirection, glm::vec3 lightDirection, bool changed,
                     const std::function<void(const glm::mat4&)>& drawOthers);

    // the shadow map for shaders that include village.glsl. The shader has to be in use
    void bind(Shader& shader, bool reflected = false) const;

    // the shader has to be in use, with its matrices set
    void draw(Shader& shader, const glm::mat4& viewProj, bool reflected = false);

    // the trunks around that point
    void findTrunks(glm::vec2 p, float within, std::vector<Boat::Obstacle>& obstacles) const;

    bool busy() const { return !pending.empty() || waiting; }

    bool enabled = true;
    bool open = false; // only the trees with much room between them, to ride through
    float winter = 0.0f; // the birches lose their leaves

private:
    struct Entry{
        Forest forest;
        GLuint VAO = 0, buffer = 0;
    };
    using Cell = std::pair<int, int>;

    int countOf(const Forest::Tile& tile, int kind) const { return open ? tile.open[kind] : tile.count[kind]; }
    bool isBare() const { return winter > 0.35f; }
    int modelOf(int kind) const { return kind == Forest::BIRCH && isBare() ? TreeModels::BARE_BIRCH : kind; }
    void drawModels(Shader& shader, const glm::mat4& viewProj);
    static void instanceAttributes();
    void createShadowMap();
    void upload(Entry& entry);
    void release(Entry& entry);

    float waterHeight;
    glm::vec3 camera = glm::vec3(0.0f);
    std::map<Cell, Entry> entries;
    std::map<Cell, std::future<Forest>> pending;
    bool wasEnabled = true, wasOpen = false, wasBare = false;
    bool waiting = true; // for a village, the trees have to know where the houses are

    TreeModels models;
    GLuint shadowTexture = 0, shadowFBO = 0;
    GLuint closeVAO = 0, closeBuffer = 0; // the few trees that are drawn as models, collected in every frame

    glm::mat4 shadowMatrix = glm::mat4(1.0f);
    glm::vec3 shadowCenter = glm::vec3(1e9f), shadowLight = glm::vec3(0.0f);
};

#endif
