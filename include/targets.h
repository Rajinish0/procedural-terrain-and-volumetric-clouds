#ifndef TARGETS_H
#define TARGETS_H

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <cmath>
#include <functional>
#include <memory>
#include <random>
#include <utility>
#include <vector>
#include "boat.h"
#include "shader.h"
#include "shape_mesh.h"
#include "villages.h"

/*
What the gaucho shoots at: bottles and cans on the fence next to a village, see Village::Stand. Glass breaks into
pieces, a can jumps away and can be hit again on the ground. After a while somebody puts up new ones.
Behind some of the fences there are wooden plates. They fall over, or swing on their ropes. The first hit starts
the clock: whoever gets all of them in time hears the bell, otherwise they stand up again. The lanterns next to them
are lit at night, until somebody shoots at them.
*/
class Targets{
public:
    static constexpr float NEAR = 260.0f, GONE = 320.0f, THINGS_DISTANCE = 130.0f;
    static constexpr float TOP = 1.06f;       // m, the board where they stand
    static constexpr int   FEWEST = 5, MOST = 7;
    static constexpr float REFILL = 14.0f;    // seconds after the last one, when he doesn't look
    static constexpr int   MOST_SHARDS = 150;
    static constexpr int   BOTTLES = 3;       // shapes
    static constexpr float LIMIT = 18.0f, REST = 9.0f; // seconds for all plates, and until they stand up after that
    static constexpr float PLATE = 0.30f, BEAM = 1.95f; // m, radius of a plate, and the height of what it hangs on
    static constexpr float ROPE = 0.17f;      // m, from its middle to the side
    static constexpr float RELIT = 50.0f;     // seconds, when he doesn't look
    static constexpr float LAMPS_DISTANCE = 110.0f;

    // see targets_f.glsl
    enum Material {STEEL, GRIP, GLASS, TIN, WOOD, LIGHT, PAINTED, HEMP};
    enum Kind {BOTTLE, CAN};

    struct Thing{
        Kind kind = BOTTLE;
        int shape = 0;
        glm::vec3 tint = glm::vec3(1.0f);
        glm::vec3 position = glm::vec3(0.0f); // of its middle
        glm::quat turn = glm::quat(1, 0, 0, 0);
        glm::vec3 velocity = glm::vec3(0.0f), spin = glm::vec3(0.0f); // radians per second, in the world
        enum State {STANDS, MOVES, LIES, GONE} state = STANDS;
        float time = 0.0f; // seconds in the air, or until it lies still
        glm::vec3 up() const { return turn * glm::vec3(0.0f, 1.0f, 0.0f); }
    };
    struct Plate{
        glm::vec3 foot = glm::vec3(0.0f);  // of its post, or below the beam
        float height = 1.5f;               // of its middle
        bool hangs = false, hit = false;
        float angle = 0.0f, speed = 0.0f;  // radians, backwards. It turns around its foot, or around the beam
        float roll = 0.0f, rolling = 0.0f; // when one of the ropes is gone
        float lies = 1.5f;                 // the angle when it is on the ground
        bool stands() const { return !hit && (hangs || std::fabs(angle) < 0.25f); }
    };
    struct Lantern{
        glm::vec3 foot = glm::vec3(0.0f);  // of the lantern, on top of its post
        float turn = 0.0f, dark = -1.0f;   // dark: seconds since it was hit, or -1
        float rock = 0.0f, rocking = 0.0f; // radians
        bool isLit() const { return dark < 0.0f; }
        glm::vec3 flame() const { return foot + glm::vec3(0.0f, 0.18f, 0.0f); }
    };
    struct Stand{
        std::pair<int, int> cell;
        glm::vec3 middle = glm::vec3(0.0f);           // of the board
        glm::vec2 along = glm::vec2(1, 0), out = glm::vec2(0, 1);
        std::vector<Thing> things;
        std::vector<Plate> plates;
        std::vector<Lantern> lanterns;
        float clock = -1.0f, rest = -1.0f;            // seconds since the first plate was hit, and since the last one
        glm::vec3 range = glm::vec3(0.0f);            // the middle of everything, and how far it goes
        float reach = 3.5f;
        struct Box{ glm::vec3 lo, hi; };              // right is along, up, and out. Around the middle
        std::vector<Box> boxes;
        ShapeMesh mesh;
        float empty = 0.0f, sunlit = 1.0f;
        int filled = 0;                               // how often
    };
    struct Shard{
        int mesh;
        glm::vec3 tint, position, velocity, spin;
        glm::quat turn;
        float life, size;
        bool lies = false, heard = false;
    };
    // FALLS: a plate on the ground. START, WON, LOST: the clock of the plates
    struct Sound{ enum Kind {GLASS, SHARDS, CAN, CAN_FALLS, PLATE, FALLS, START, WON, LOST} kind; glm::vec3 position; float volume; };

    struct World{
        std::function<const Village*(glm::ivec2)> village; // nullptr while nobody knows
        std::function<float(glm::vec2)> ground;
        std::function<float(glm::vec3)> sunlit;
    };
    explicit Targets(World world) :world(std::move(world)) {}

    void update(float dt, glm::vec3 camera, glm::vec3 view);

    // where a bullet goes. way: its length is 1
    struct Hit{
        enum What {NOTHING, THING, BOARD, PLATE, LANTERN} what = NOTHING;
        float distance = 1e9f;
        int stand = 0, thing = 0;
    };
    Hit trace(glm::vec3 from, glm::vec3 way, float furthest) const;
    // and what it does there
    void shoot(const Hit& hit, glm::vec3 at, glm::vec3 way);

    // the fences
    void findObstacles(glm::vec2 p, float within, std::vector<Boat::Obstacle>& obstacles) const;

    // the shader has to be in use, with its matrices set
    void draw(Shader& shader, const glm::mat4& viewProj, glm::vec3 camera, bool reflected);
    void drawShadows(Shader& shader, const glm::mat4& viewProj);
    bool changed(){ const bool c = isNew; isNew = false; return c; } // the shadows

    bool hear(Sound& sound);

    // the nearest lanterns that are lit. xyz and how bright it is, 0..1. Returns how many there are
    int findLights(glm::vec3 camera, glm::vec4* lights, int most) const;

    const std::vector<std::unique_ptr<Stand>>& getStands() const { return stands; }
    const std::vector<Shard>& getShards() const { return shards; }

    bool enabled = true;

    static constexpr float CAN_HEIGHT = 0.118f, CAN_RADIUS = 0.038f;
    static float heightOf(const Thing& t);
    static float radiusOf(const Thing& t);

private:
    std::unique_ptr<Stand> build(std::pair<int, int> cell, const Village::Stand& plan) const;
    void fill(Stand& stand) const;
    void move(const Stand& stand, Thing& t, float dt);
    void move(Shard& s, float dt);
    void move(Stand& stand, Plate& p, float dt);
    void move(Lantern& l, float dt);
    void runClock(Stand& stand, float dt);
    static glm::mat4 matrixOf(const Stand& stand, const Plate& p); // of its middle, it looks to -z
    void shatter(const Thing& t, glm::vec3 at, glm::vec3 way);
    // the highest thing below p that carries something: the board or the ground
    float floorAt(glm::vec3 p) const;
    void createMeshes();
    void drawPlate(Shader& shader, const Stand& stand, const Plate& p, bool close);
    float random(float from, float to){ return std::uniform_real_distribution<float>(from, to)(generator); }

    World world;
    std::vector<std::unique_ptr<Stand>> stands;
    std::vector<Shard> shards;
    std::vector<Sound> sounds;
    std::mt19937 generator{7};
    bool isNew = false;
    unsigned tick = 0;
    float quiet = 0.0f; // seconds until shards are heard again

    // The pieces that a bottle breaks into. Without OpenGL only their middles are known
    struct Piece{ glm::vec3 middle; ShapeMesh mesh; };
    std::vector<std::unique_ptr<Piece>> pieces;
    int firstPiece[BOTTLES + 1] = {};
    ShapeMesh bottles[BOTTLES], can, plate, post, rope, lamp[2]; // of the lantern: metal and glass
    bool uploaded = false;
};

#endif
