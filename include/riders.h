#ifndef RIDERS_H
#define RIDERS_H

#include <glm/glm.hpp>
#include <functional>
#include <memory>
#include <random>
#include <string>
#include <vector>
#include "horse.h"
#include "people.h"
#include "route.h"

/*
Other riders who travel through the land around the player. They pass him, slow down and wave back.
*/
class Riders{
public:
    static constexpr int   MOST = 2;
    static constexpr float GONE = 330.0f, SEEN = 300.0f;

    struct Rider{
        std::unique_ptr<Horse> horse;
        std::unique_ptr<Route> route;
        glm::vec2 goal = glm::vec2(0.0f), home = glm::vec2(0.0f); // home: where he came from, that way is always open
        float pace = 3.4f;      // m/s
        int failures = 0;       // goals in a row that can't be reached
        float greeted = 0.0f, rests = 0.0f, stuck = 0.0f, sunlit = 1.0f, measure = 0.0f;
        glm::vec2 last = glm::vec2(0.0f);
    };

    struct World{
        std::function<float(glm::vec2)> ground;
        std::function<bool(glm::vec2)> isRideable;  // no water, no houses, not too steep, not on the rails
        std::function<void(glm::vec3, float, std::vector<Boat::Obstacle>&)> obstacles;
        std::function<float(glm::vec3)> sunlit;
    };

    Riders(const std::string& directory, float waterHeight, World world, unsigned int seed = std::random_device{}());

    // wanted: how many of them travel now. view: where the camera looks, they don't appear in front of it
    void update(float dt, const People::Player& player, glm::vec2 view, int wanted);

    void draw(Shader& shader, Horse& model, glm::vec3 camera, bool reflected, const std::function<void(const Rider&)>& light);
    void drawShadows(Shader& shader, Horse& model, glm::vec3 center, float radius);
    bool isAnybody(glm::vec3 center, float radius) const;

    void findObstacles(glm::vec2 p, float within, std::vector<Boat::Obstacle>& obstacles) const;
    std::vector<Rider>& getRiders() { return riders; }

    bool enabled = true;

private:
    // first a way that passes the player is searched, then somebody rides on it
    bool plan(const People::Player& player, glm::vec2 view);
    void launch(const People::Player& player);
    void ride(Rider& rider, float dt, const People::Player& player);
    glm::vec2 goalFor(glm::vec2 from, glm::vec2 player);
    float random(float from, float to){ return std::uniform_real_distribution<float>(from, to)(generator); }

    std::string directory;
    float waterHeight;
    World world;
    std::mt19937 generator;
    std::vector<Rider> riders;
    std::unique_ptr<Route> way; // of the next one
    glm::vec2 from = glm::vec2(0.0f), to = glm::vec2(0.0f);
    float pause = 4.0f;
};

#endif
