#ifndef RAILWAY_H
#define RAILWAY_H

#include <glm/glm.hpp>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <random>
#include <utility>
#include <vector>
#include "boat.h"
#include "railway_models.h"
#include "smoke.h"
#include "shader.h"
#include "track.h"

/*
The railway around the camera, and the trains on it. On every line near the player there is one train
at a time. It stops at the stations and vanishes in the distance, some time later the next one comes.
*/
class Railway{
public:
    static constexpr float VIEW_DISTANCE = 880.0f, REFLECTION_DISTANCE = 260.0f;
    static constexpr float OPEN_DISTANCE = 150.0f; // the tunnels are black inside further away
    static constexpr float SPEED = 15.0f, BRAKES = 0.9f, PULL = 0.55f;
    static constexpr int   COACHES = 3, CARS = COACHES + 1;
    static constexpr float LENGTH = RailwayModels::LOCOMOTIVE + COACHES * RailwayModels::COACH;
    static constexpr float WAITS = 13.0f; // seconds in a station
    static constexpr int   LIGHTS = 16;   // along a stretch, see railway_v.glsl

    explicit Railway(float waterHeight, unsigned int seed = std::random_device{}());

    struct Train{
        glm::ivec2 cell;      // the stretch where its front is
        float distance;       // from the beginning of the stretch
        float forwards;       // 1 to the east, -1 to the west
        float speed = 0.0f, waiting = 0.0f;
        glm::ivec2 served = glm::ivec2(1 << 30); // the last stop
        float horn = 0.0f;    // seconds until it may blow it again
        float rolled = 0.0f;  // m, turns the wheels
        float pull = 0.0f;    // 0..1, how hard the locomotive works
        float idle = 0.0f;    // seconds until the next small puff
        float sunlit = 1.0f;
        struct Car{ glm::vec3 position, forwards; bool visible; } cars[CARS] = {};
    };

    // Starts and collects the background work and moves the trains. player: somebody who might stand on the
    // rails, nullptr when nobody is on the ground
    void update(float dt, glm::vec3 camera, const glm::vec3* player);

    // the shaders have to be in use, with their matrices set. sunlit tells whether the light reaches a place
    void draw(Shader& shader, const glm::mat4& viewProj, bool reflected, const std::function<float(glm::vec3)>& sunlit);
    void drawShadows(Shader& shader, const glm::mat4& viewProj);
    // true when the shadows have to be drawn again: something new is there, or a train is close
    bool changed(glm::vec3 camera);

    // The ground with the track on it, for the horse. feet: how high up it is, it can be on a bridge or below it
    float heightAt(glm::vec2 p, float ground, float feet) const;
    // what keeps the horse on a bridge or in a tunnel
    void findRailings(glm::vec3 feet, std::vector<Boat::Obstacle>& obstacles) const;
    // the pillars of the bridges
    void findObstacles(glm::vec2 p, float within, std::vector<Boat::Obstacle>& obstacles) const; // only the pillars
    // the same for a horse, that can be on a bridge or below it, and the train
    void findObstacles(glm::vec3 feet, float within, std::vector<Boat::Obstacle>& obstacles) const;
    bool isOnTrack(glm::vec3 feet) const;
    // the platforms around, where somebody could wait
    void findPlatforms(glm::vec2 p, float within, std::vector<RailwayModels::Platform>& platforms) const;

    // How many m that place is behind the entrance of a tunnel, 0 outside
    float inTunnel(glm::vec3 p) const;
    // moves the camera closer when the wall of a tunnel is between it and the player
    void confine(glm::vec3 player, glm::vec3& camera) const;
    // The light in a tunnel for something at that place, see village.glsl. The shader has to be in use
    void light(Shader& shader, glm::vec3 p) const;
    // The holes for the tunnels in the ground of a square. The shader is one with TUNNELS and has to be in use
    static constexpr int CUTS = 32;
    std::vector<RailwayModels::Cut> cut(glm::vec2 lo, glm::vec2 hi) const;

    // is there a pillar in the water?
    bool isPier(glm::vec2 p, float room) const;

    // A point on the track in the middle of a 10 m wide patch of grass and its direction (twice as long in a tunnel), zero when there is none:
    // there the grass doesn't grow
    glm::vec4 trackIn(glm::vec2 middle) const;

    struct Noise{ float volume = 0.0f, speed = 0.0f; }; // of the nearest train, at the camera
    Noise listen(glm::vec3 camera) const;
    // CHUFF: twice in every turn of the wheels. WHISTLE: somebody stands in the way. STEAM: it lets off steam in a station
    struct Sound{ enum Kind {CHUFF, WHISTLE, STEAM} kind; glm::vec3 position; float volume, ago; }; // seconds
    bool hear(Sound& sound);

    const std::vector<Train>& getTrains() const { return trains; }
    // that are built, for the map
    template<class F> void forEachStretch(F f) const { for (const auto& [cell, entry] : entries) f(*entry->stretch); }
    bool busy() const { return pending.valid(); }

    // smoke and steam, on top of the finished picture. The shader has to be in use
    void drawSmoke(Shader& shader, Camera& camera, GLuint depthTexture, float fade) { if (enabled) smoke.draw(shader, camera, depthTexture, fade); }
    const Smoke& getSmoke() const { return smoke; }

    std::vector<glm::vec3> animals; // the trains brake for them too
    bool enabled = true;

private:
    struct Entry{
        std::shared_ptr<const Stretch> stretch;
        ShapeMesh mesh;
        glm::vec3 origin = glm::vec3(0.0f), lo = glm::vec3(1e9f), hi = glm::vec3(-1e9f); // around the mesh
        std::vector<RailwayModels::Pier> piers;
        std::vector<RailwayModels::Cut> cuts;
        std::vector<RailwayModels::Platform> platforms;
        std::vector<float> depth; // for every point: how far it is in a tunnel
        float lit[LIGHTS];
        int measured = 0;
    };
    using Cell = std::pair<int, int>;

    struct Place{ const Entry* entry = nullptr; int index = 0; float aside = 1e9f; };
    Place nearestTo(glm::vec2 p, float reach) const; // on the track
    float platformAt(glm::vec2 p) const; // height of a platform there, -1000 or less when there is none
    static bool isVisible(const Entry& entry, const glm::mat4& viewProj);
    static bool isVisible(const Train::Car& car, const glm::mat4& viewProj);
    static std::unique_ptr<Entry> build(glm::ivec2 cell, float waterHeight);
    const Entry* find(glm::ivec2 cell) const;
    // a place that far behind another one, false where the track isn't built yet
    bool follow(glm::ivec2 cell, float distance, float forwards, float behind, glm::vec3& position) const;
    void launch(int row, glm::vec3 camera);
    void drive(Train& train, float dt, const glm::vec3* player);
    // the furthest it may drive so that it stops in front of somebody on the rails, 1e9f when nobody is there
    float roomBefore(const Train& train, glm::vec3 somebody) const;
    bool placeCars(Train& train) const;
    void puff(Train& train, float dt, float before);
    void drawCar(Shader& shader, const Train& train, int car) const;
    float random(float from, float to){ return std::uniform_real_distribution<float>(from, to)(generator); }

    float waterHeight;
    std::map<Cell, std::unique_ptr<Entry>> entries;
    std::future<std::unique_ptr<Entry>> pending;
    Cell pendingCell;
    glm::vec3 camera = glm::vec3(0.0f);
    std::vector<Train> trains;
    std::map<int, float> pauses; // seconds until the next train on a line
    std::vector<Sound> sounds;
    Smoke smoke;
    std::mt19937 generator;
    ShapeMesh locomotive, coach, driver, smallWheel, sideRod, mainRod, piston;
    bool isNew = false, trainWasClose = false, skipped = false;
    size_t turn = 0;
};

#endif
