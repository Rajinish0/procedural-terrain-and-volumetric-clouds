#ifndef SEA_LIFE_H
#define SEA_LIFE_H

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <deque>
#include <functional>
#include <random>
#include <vector>
#include "shader.h"
#include "shape_mesh.h"

/*
A whale that comes up to breathe and dives with its tail up, or jumps out of the water, and
dolphins that swim along with the boat. The body follows the way that the head has taken.
SeaLife::update moves them (no OpenGL needed).
*/
class SeaLife{
public:
    static constexpr int   SPINE = 10;  // see animal_v.glsl
    static constexpr int   RINGS = 10;  // see w_f.glsl
    static constexpr int   MAX_DROPS = 1500;
    static constexpr float WHALE_LENGTH = 12.5f, DOLPHIN_LENGTH = 2.9f;

    enum Kind {WHALE, DOLPHIN};
    struct Animal{
        Kind kind;
        glm::vec3 spine[SPINE]; // from the nose to the tail
        float heading, roll;
    };
    // SHEET: a piece of thrown up water that tears apart
    // DUST: from the hooves of the horse. SMOKE and FLAME: from an exhaust
    enum Water {DROP, MIST, SHEET, DUST, SMOKE, FLAME};
    struct Drop{
        glm::vec3 position; float size, alpha; glm::vec3 velocity;
        float t, water, seed; // t: 0..1, how much of its life is over
        float age, life, growth, start, dense;
    };
    // something that cuts through the water and throws it out to a side
    struct Jet{ glm::vec3 position, velocity, out; float strength, seconds; };
    struct Ring{ glm::vec2 position; float age, strength; }; // on the water, after a splash
    struct Sound{ enum Kind {BLOW, SPLASH} kind; glm::vec3 position; float volume; };

    SeaLife(float waterHeight, std::function<float(glm::vec2)> depth, unsigned int seed = std::random_device{}());
    ~SeaLife();
    SeaLife(const SeaLife&) = delete;
    SeaLife& operator=(const SeaLife&) = delete;

    bool enabled = true;

    // others: ships that they keep away from
    void update(float dt, glm::vec3 player, glm::vec2 velocity, bool sailing, const std::vector<glm::vec2>& others);

    // Lets them appear now, if there is a place. For tests and pictures
    bool callWhale(glm::vec2 player, glm::vec2 direction, bool jump, const std::vector<glm::vec2>& others = {});
    bool callDolphins(glm::vec2 player, glm::vec2 velocity, bool sailing);

    // the shaders have to be in use
    void draw(Shader& shader, const std::function<float(glm::vec3)>& sunlit);
    void drawSpray();
    void apply(Shader& waterShader) const;

    void spray(const Jet& jet);
    // a hoof in shallow water, or on dry sand
    void step(glm::vec3 p, glm::vec2 velocity, float strength, bool inWater);
    // a cloud behind a wheel, it grows and hangs in the air for a while
    void dust(glm::vec3 p, glm::vec2 velocity, float strength);
    // a small puff out of an exhaust, and a flame that lasts until the next update. way: where the pipe points to
    void smoke(glm::vec3 p, glm::vec3 velocity, float strength);
    void flame(glm::vec3 p, glm::vec3 way, float strength);
    // somebody drinks there, and then the mouth is wet for a while (1 .. 0)
    void sip(glm::vec3 lips);
    void drip(glm::vec3 lips, float wet, float dt);
    void addSound(Sound sound) { sounds.push_back(sound); }

    bool hear(Sound& sound);

    const std::vector<Animal>& getAnimals() const { return animals; }
    const std::vector<Drop>& getDrops() const { return drops; }

private:
    // the way of the head
    struct Trail{
        std::deque<glm::vec3> points; // the newest is the first
        void add(glm::vec3 p, float length);
        glm::vec3 at(float distance) const;
    };
    struct Whale{
        enum State {GONE, SWIM, BREATHE, DIVE, JUMP} state = GONE;
        glm::vec3 head;
        float heading = 0.0f, pitch = 0.0f, roll = 0.0f, turn = 0.0f;
        float way = 0.0f, time = 0.0f; // since the state began
        float tail = 0.0f, beat = 0.0f; // how much the tail is lifted, and its movement
        int breaths = 0;
        bool blown = false, splashed = false;
        Trail trail;
        glm::vec3 center;              // while it jumps
    };
    struct Dolphin{
        glm::vec3 position, velocity;
        glm::vec2 place; // next to the boat: right, forwards
        float heading, phase, wait;
        bool leaping = false, flying = false;
        Trail trail;
    };

    void moveWhale(float dt, glm::vec3 player, const std::vector<glm::vec2>& others);
    void moveDolphins(float dt, glm::vec3 player, glm::vec2 velocity, bool sailing, const std::vector<glm::vec2>& others);
    void begin(Whale::State state){ whale.state = state; whale.way = whale.time = 0.0f; whale.blown = whale.splashed = false; }
    void blow(glm::vec3 p, glm::vec2 forwards, float strength, float dt);
    void splash(glm::vec3 p, glm::vec2 velocity, float strength);
    void createMeshes();
    void add(Drop d, Water water, float dense);
    float random(float from, float to){ return std::uniform_real_distribution<float>(from, to)(generator); }

    float waterHeight;
    std::function<float(glm::vec2)> depth;
    std::mt19937 generator;

    Whale whale;
    float untilWhale;
    std::vector<Dolphin> dolphins;
    float untilDolphins, staying = 0.0f;
    bool escorting = false;
    glm::vec2 course = glm::vec2(0.0f); // when they only pass by, or leave

    std::vector<Animal> animals;
    std::vector<Drop> drops;
    unsigned int added = 0;
    std::vector<Ring> rings;
    static float lifeOf(const Ring& r){ return r.strength < 0.1f ? 2.6f : 4.0f + 6.0f * r.strength; } // seconds, see w_f.glsl
    void addRing(glm::vec2 p, float strength);
    std::vector<Sound> sounds;

    ShapeMesh meshes[2];
    GLuint sprayVAO = 0, sprayBuffer = 0;
};

#endif
