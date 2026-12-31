#ifndef RACE_H
#define RACE_H

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "buggy.h"
#include "circuit.h"
#include "gaucho.h"
#include "race_models.h"
#include "shader.h"

/*
The race tracks around the player, and the three drivers who wait at the nearest one. When the player stops
in the free place behind the starting line, the lamps of the gate begin to count, and it goes LAPS times
around. The others drive the same car with the same physics, they only know the track by heart.
*/
class Race{
public:
    static constexpr int   DRIVERS = 3, LAPS = 3;
    static constexpr float VIEW_DISTANCE = 620.0f, REACH = 500.0f;
    static constexpr float CAR_DISTANCE = 420.0f;
    static constexpr float COUNTDOWN = 3.6f; // seconds, then the lamps are green
    static constexpr float LOST = 160.0f;    // m from the track, then he doesn't race any more
    static constexpr float SHORTCUT = 55.0f; // m that somebody may leave out at once

    struct World{
        std::function<float(glm::vec2)> ground;
        // what is in the way next to the track
        std::function<void(glm::vec3 p, float around, std::vector<Boat::Obstacle>& obstacles)> obstacles;
        // horses and people, they can be on the track. The drivers go around them
        std::function<void(glm::vec3 p, float around, std::vector<Boat::Obstacle>& obstacles)> living;
    };

    enum State {WAITING, COUNTING, RACING, OVER}; // over: they drive back to their places

    Race(const std::string& directory, float waterHeight, World world);
    ~Race();
    Race(const Race&) = delete;
    Race& operator=(const Race&) = delete;

    // player: his car, nullptr when he isn't in it. grip: of the dirt, less in rain and snow
    void update(float dt, glm::vec3 camera, Buggy* player, float grip);

    // what the track does to the grip, and is it dusty there?
    float gripAt(glm::vec2 p) const;
    bool isOnTrack(glm::vec2 p) const;
    bool isNear(glm::vec2 p, float margin) const; // to any track, m from its edge

    // the free place at the nearest starting line, false when there is none within that distance
    bool findStart(glm::vec2 from, float within, glm::vec2& position, float& heading) const;

    struct Driver{
        Buggy car;
        glm::vec3 paint;
        glm::vec4 poncho;
        float skill = 1.0f;
        float way = 0.0f;      // m since the starting line of the first lap, negative before it
        float along = 0.0f;    // on the track
        float aside = 0.0f, wanted = 0.0f; // to the right of its middle, and where he wants to be
        float finished = 0.0f; // seconds, 0 while he is still racing
        float stuck = 0.0f, sunlit = 1.0f, reaction = 0.2f;
    };
    const std::vector<Driver>& getDrivers() const { return drivers; }
    const Circuit* getCircuit() const { return nearest ? nearest->circuit.get() : nullptr; } // the nearest one
    State getState() const { return state; }
    int getPlace() const; // of the player, 1 is the first
    int getLap() const;   // that he is in, from 1
    float getTime() const { return time; } // seconds since it began
    float getWay() const { return playerWay; }
    // where he has to go on, when he has left the track
    bool findWayBack(glm::vec2& p) const;

    struct Sound{ enum Kind {LAMP, GO, LAP, FINISH, CRASH, TREE, BANG} kind; glm::vec3 position; float volume; };
    bool hear(Sound& sound);
    // who drives over it moves aside, so nobody has to
    void findObstacles(glm::vec2 p, float within, std::vector<Boat::Obstacle>& obstacles, bool cars) const;

    // The shader has to be in use, with its matrices set. sunlit tells whether the light reaches a place
    void draw(Shader& shader, const glm::mat4& viewProj, glm::vec3 camera, bool reflected, const std::function<float(glm::vec3)>& sunlit);
    void drawShadows(Shader& shader, const glm::mat4& viewProj); // of what stands at the track
    // a single car, also the one of the player
    void drawCar(Shader& shader, const Buggy& car, glm::vec3 paint);
    static glm::vec3 playerPaint() { return {0.78f, 0.115f, 0.012f}; }
    // Who sits in it: the shader of the horses has to be in use
    void drawDriver(Shader& shader, Gaucho& model, const Buggy& car, glm::vec4 poncho);
    void drawCars(Shader& shader, const glm::mat4& viewProj, glm::vec3 center, float radius);
    void drawPeople(Shader& shader, Gaucho& model, glm::vec3 center, float radius, const std::function<void(const Driver&)>& light);
    bool isAnybody(glm::vec3 center, float radius) const;

    // The dirt on the ground, for shaders that include circuit.glsl. The shader has to be in use
    void bind(Shader& shader, bool reflected) const;
    // true once when there is something new for the shadows
    bool changed() { const bool c = isNew; isNew = false; return c; }
    bool busy() const { return pending.valid(); }

    template<class F> void forEachCircuit(F f) const { for (const auto& [region, e] : entries) if (e->circuit->exists()) f(*e->circuit); }

    bool enabled = true;

    // How fast the car can go at every point of a track. No OpenGL needed
    static std::vector<float> measureSpeeds(const Circuit& circuit);
    // Distance to the middle of the track, 1 is SPREAD. For the ground
    static constexpr int   MASK = 512;
    static constexpr float SPREAD = 12.0f;
    static std::vector<glm::u16> paintMask(const Circuit& circuit, glm::vec2& corner, float& size);

private:
    struct Entry{
        std::shared_ptr<const Circuit> circuit;
        std::vector<float> speeds;
        std::vector<glm::u16> mask;
        glm::vec2 corner = glm::vec2(0.0f);
        float size = 1.0f;
        GLuint texture = 0;
        RaceModels::Props props;
        ~Entry();
    };
    using Cell = std::pair<int, int>;
    static std::unique_ptr<Entry> build(glm::ivec2 region, float waterHeight);
    void loadAround(glm::vec2 p);
    void upload(Entry& entry);

    glm::vec2 placeOf(int i, float* heading = nullptr) const; // on the grid, the last one is for the player
    void line();      // all of them at their places
    void begin();     // the lamps
    void drive(Driver& d, float dt, float grip);
    void bump(Buggy& a, Buggy& b);
    static bool follow(const Circuit& c, glm::vec2 p, float& way, float& along, float& aside);
    bool isWaiting(const Driver& d, int i) const;

    std::string directory; // of the car
    float waterHeight;
    World world;
    std::map<Cell, std::unique_ptr<Entry>> entries;
    std::future<std::unique_ptr<Entry>> pending;
    Cell pendingRegion;
    Entry* nearest = nullptr;
    std::vector<Driver> drivers;
    State state = WAITING;
    float time = 0.0f, ready = 0.0f;
    float playerWay = 0.0f, playerAlong = 0.0f, playerAside = 0.0f, playerFinished = 0.0f;
    int lamps = 0;     // red ones
    bool isNew = false, joined = false;
    Buggy* player = nullptr;
    glm::vec3 camera = glm::vec3(0.0f);
    std::vector<Sound> sounds;

    RaceModels::Car model;
    std::unique_ptr<GauchoPose> pose;
};

#endif
