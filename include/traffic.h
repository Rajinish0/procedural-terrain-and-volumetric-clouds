#ifndef TRAFFIC_H
#define TRAFFIC_H

#include <glm/glm.hpp>
#include <functional>
#include <random>
#include <vector>
#include "boat.h"
#include "shape_mesh.h"
#include "ship_models.h"
#include "deliveries.h"
#include "route.h"

/*
Fishing boats, sailing boats, a freighter and a ferry that sail between the villages around the player. They follow the same
kind of route as the one in the navigation circle, and give way to each other and to the player.
*/
class Traffic{
public:
    static constexpr int   SHIPS = 6;           // see w_f.glsl
    static constexpr float BERTH = 17.0f;       // they wait that far in front of a pier, it stays free for the player
    static constexpr float GONE = 720.0f;       // further away they are taken away

    enum Kind {FISHING, FERRY, FREIGHTER, SAILBOAT, KINDS};
    struct Horn{ glm::vec3 position; float pitch; };
    static const ShipModels::Shape& shapeOf(Kind kind);
    struct Ship{
        Kind kind;
        glm::vec3 hull, trim;            // colors
        glm::vec2 position;
        float heading, turn = 0.0f;      // like the one of Boat, but in radians
        float speed = 0.0f;
        std::vector<glm::vec2> way;      // empty: it waits for a new one
        size_t next = 1;
        float waiting = 0.0f, apart = 100.0f, stuck = 0.0f;
        glm::vec2 village = glm::vec2(0.0f); // where it is, or where it goes
        float lift = 0.0f, pitch = 0.0f, roll = 0.0f;

        float length() const { return shapeOf(kind).length; }
        float width() const { return shapeOf(kind).width; }
        glm::vec2 bow() const { return {std::sin(heading), -std::cos(heading)}; }
    };

    Traffic(float waterHeight, std::function<float(glm::vec2)> depth, unsigned int seed = std::random_device{}());

    bool enabled = true;

    // time and waves are those of the water. boat is the one of the player, or nullptr when it isn't there
    void update(float dt, float time, float waves, glm::vec2 player, const Boat* boat, const std::vector<Deliveries::Pier>& piers);

    // to be added to those of the player
    void addObstacles(glm::vec2 p, std::vector<Boat::Obstacle>& obstacles) const;

    // the shader has to be in use. sunlit tells whether the light reaches a place
    void draw(Shader& shader, Boat& model, glm::vec3 camera, float distance, const std::function<float(glm::vec3)>& sunlit);

    // for the wakes, see w_f.glsl
    void apply(Shader& waterShader) const;

    // a ship that blows its horn, because the player has just bumped into it
    bool hear(Horn& horn);

    const std::vector<Ship>& getShips() const { return ships; }

private:
    void search(glm::vec2 player, const std::vector<Deliveries::Pier>& piers);
    void launch(glm::vec2 player);
    void sail(Ship& ship, float dt, const Boat* boat);
    void keepApart(float dt);
    glm::mat4 matrixOf(const Ship& ship) const;
    void complain(Ship& ship, float dt, const Boat& boat);
    Kind missing() const;
    float random(float from, float to){ return std::uniform_real_distribution<float>(from, to)(generator); }

    float waterHeight;
    std::function<float(glm::vec2)> depth;
    std::mt19937 generator;
    std::vector<Ship> ships;
    std::vector<Horn> horns;

    // one route is searched at a time
    Route route;
    bool searching = false;
    int searchingFor = -1; // a ship, or -1 for a new one
    glm::vec2 from = glm::vec2(0.0f), to = glm::vec2(0.0f), toVillage = glm::vec2(0.0f);
    float pause = 0.0f, age = 0.0f;

    ShapeMesh models[KINDS]; // the one for FISHING belongs to Boat
};

#endif
