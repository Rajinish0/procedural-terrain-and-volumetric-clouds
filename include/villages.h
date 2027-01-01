#ifndef VILLAGES_H
#define VILLAGES_H

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <future>
#include <map>
#include <memory>
#include <utility>
#include <functional>
#include <vector>
#include "boat.h"
#include "deliveries.h"
#include "lighting.h"
#include "shader.h"

/*
Fjord villages on the shores. The world is divided into cells, and every cell with a good place
has one village. It only depends on the cell, so it is still there when the player comes back.
*/
struct Village{
    enum Type {HOUSE, TOWER, LIGHTHOUSE, PIER, BOAT, TYPES};

    static constexpr float CELL   = 280.0f; // world units
    static constexpr float EXTENT = 72.0f;  // everything is closer to the center than this, in x and z
    static constexpr int GROUND_SIZE = 192;

    // what the vertex shader gets for every building
    struct Building{
        glm::vec3 position;   // of the floor
        float yaw;            // the front looks towards (sin, 0, cos)
        glm::vec3 size;       // width, height of the walls, depth
        float roof;           // height of the roof
        glm::vec3 color;
        float seed;           // 0..1
        glm::vec3 roofColor;
        float windows;        // 0 or 1
        glm::u8vec4 horizons[3]; // height of the mountains around, see SunPath::HORIZONS
    };

    bool exists = false;
    glm::vec3 center = glm::vec3(0.0f);
    std::vector<Building> buildings[TYPES];
    bool hasLighthouse = false;
    glm::vec3 lamp = glm::vec3(0.0f); // of the lighthouse
    bool turning = false; // it has a beam. Only a few do, otherwise the night looks like a disco
    static constexpr float BEAM_REACH = 600.0f; // from further away you don't see it
    static bool mayTurn(glm::ivec2 cell); // one of 3 x 3 cells

    // where people go: in front of the doors and at the piers
    struct Place{
        enum Kind {DOOR, CHURCH, PIER} kind;
        glm::vec2 position, out;  // out: away from the house, or over the water
        glm::vec2 inside;         // behind the door, or the end of the pier
    };
    std::vector<Place> places;

    // A board on posts with bottles and cans to shoot at, see Targets. out: away from the houses, there the bullets go
    struct Stand{
        static constexpr float HALF = 2.2f; // m, its length
        bool exists = false;
        glm::vec2 position = glm::vec2(0.0f), along = glm::vec2(1.0f, 0.0f), out = glm::vec2(0.0f, 1.0f);

        // Where there is enough room behind it: wooden plates, all of them can be seen from the shooter's place
        struct Plate{ glm::vec2 position; float height; bool hangs; }; // m, of its middle. Or it hangs on two ropes
        static constexpr int   PLATES = 6;
        static constexpr float SHOOTER = 7.0f, EYES = 1.6f, FURTHEST = 25.0f;
        std::vector<Plate> plates;    // none or PLATES
        std::vector<glm::vec2> lamps; // posts with a lantern, next to the plates
        glm::vec2 shooter() const { return position - out * SHOOTER; }
    };
    Stand stand;
    float toStand(glm::vec2 p) const; // 1e9f where there is none
    // between it and the place where the shooter stands nothing grows, and a bit behind it
    bool isRange(glm::vec2 p, float margin) const;

    // what the houses do to the ground around them: light at night, darkness next to walls, paths
    std::vector<glm::u8vec4> ground;

    // onlyPlan: without the light on the walls and on the ground, that takes the longest, and before the railway came
    static Village generate(glm::ivec2 cell, float waterHeight, bool onlyPlan = false);

    // Tears down everything that is in the way of the railway, see track.h
    void clearTrack(glm::ivec2 cell, float waterHeight);
    void findStand(glm::ivec2 cell, float waterHeight);
    void findPlates(glm::ivec2 cell, float waterHeight, const std::function<bool(glm::vec2, float)>& isClear);

    // height of the drawn terrain in world units
    static float height(glm::vec2 world, int octaves = 8);

    // How high the mountains rise in every direction of the sun, seen from that point, see bakeHorizons
    // in endless_terrain.cpp. The first step and how much longer each one is than the one before
    static void measureHorizons(glm::vec3 from, glm::u8vec4 (&horizons)[3], float step, float growth);

    // distance to the closest building. 1e9f where none is around, negative inside of one
    float toHouse(glm::vec2 p) const;
    bool isPath(glm::vec2 p) const;
    // the planks of a pier, -1000 beside them. On the land it begins with a ramp
    float pierAt(glm::vec2 p, float ground) const;
};

class Villages{
public:
    static constexpr float VIEW_DISTANCE = 880.0f; // the haze hides everything further away
    static constexpr int GROUNDS = 4, SHADOWS = 2; // only the nearest villages have these
    static constexpr float DETAIL_DISTANCE = 230.0f;     // simpler houses further away
    static constexpr float REFLECTION_DISTANCE = 520.0f;

    explicit Villages(float waterHeight);
    ~Villages();
    Villages(const Villages&) = delete;
    Villages& operator=(const Villages&) = delete;

    // starts and collects the background work, call it once per frame
    void update(glm::vec3 camera);

    // renders the shadow maps. The shader has to be in use
    void drawShadows(Shader& shader, glm::vec3 lightDirection);

    // Textures and uniforms for shaders that include village.glsl. The shader has to be in use.
    // The reflection in the water does without shadows and details on the ground
    void bind(Shader& shader, bool reflected = false) const;

    // the shader has to be in use, with its matrices set
    void draw(Shader& shader, const glm::mat4& viewProj, bool reflected = false);

    // switches on the lighthouses
    void addLights(Lighting& lighting) const;

    // the center of a random village that is between two distances away, false if there is none yet
    bool findTarget(glm::vec2 from, float closest, float furthest, unsigned int random, glm::vec3& target, bool withPier = false) const;

    // a free place at the end of the nearest pier, looking away from the land. False if there is none yet
    bool findDock(glm::vec2 from, glm::vec2& position, float& heading) const;

    // the piers and boats around that point
    void findObstacles(glm::vec2 p, std::vector<Boat::Obstacle>& obstacles, bool piers = true) const;

    // height of the planks at that place, -1000 where there is no pier
    float pierAt(glm::vec2 p, float ground) const;

    // the same for somebody on the land: the walls of the houses
    void findHouses(glm::vec2 p, std::vector<Boat::Obstacle>& obstacles) const;

    void findPiers(glm::vec2 p, float within, std::vector<Deliveries::Pier>& piers) const;

    // nullptr while it is still being generated
    const Village* find(glm::ivec2 cell) const;

    bool busy() const { return !pending.empty(); }

    bool enabled = true;

private:
    struct Entry{
        Village village;
        GLuint VAO = 0, buffer = 0;
        int first[Village::TYPES] = {};
    };
    using Cell = std::pair<int, int>;

    void createMeshes();
    void createTextures();
    void upload(Entry& entry);
    void release(Entry& entry);
    void drawVillage(Shader& shader, const Entry& entry, bool detailed) const;

    float waterHeight;
    glm::vec3 camera = glm::vec3(0.0f);
    std::map<Cell, Entry> entries;
    std::map<Cell, std::future<Village>> pending;
    std::vector<Cell> nearest; // sorted by distance, only existing villages

    GLuint meshBuffer = 0, groundTexture = 0, shadowTexture = 0, shadowFBO = 0;
    int meshFirst[2][Village::TYPES] = {}, meshCount[2][Village::TYPES] = {}; // detailed and simple
    Cell groundCells[GROUNDS];
    bool groundUsed[GROUNDS] = {};
    glm::mat4 shadowMatrix[SHADOWS];
    float shadowFade[SHADOWS] = {};
    // what is in the shadow maps, they are only rendered again when that changes
    Cell shadowCells[SHADOWS];
    glm::vec3 shadowLight[SHADOWS] = {};
};

#endif
