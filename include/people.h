#ifndef PEOPLE_H
#define PEOPLE_H

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <utility>
#include <vector>
#include "boat.h"
#include "footpaths.h"
#include "gaucho_pose.h"
#include "villages.h"

/*
The people in the villages. They walk from door to door, look at the water from the piers, talk to each other
and go home at night or when it rains. When the player comes by, they look at him and some of them wave.
Where they come from: models/people/Read-Me.txt
*/
class People{
public:
    enum Kind {FISHER, OLD_MAN, YOUNG_MAN, WOMAN, OLD_WOMAN, CHILD, KINDS};
    enum Doing {INSIDE, WALKING, ENTERING, STANDING, TALKING, WATCHING};
    static constexpr float NEAR = 210.0f, GONE = 260.0f;  // from the middle of a village
    static constexpr float SEEN = 170.0f, DETAILED = 20.0f; // from the camera
    static constexpr int   MOST = 14;                     // in one village

    struct Person{
        Kind kind;
        glm::vec3 top, low;      // colors of the clothes
        float speed;             // when he walks, m/s
        float rank;              // 0..1, the higher the sooner he goes home
        GauchoPose pose;
        GauchoPose::Body body;
        Doing doing = STANDING;
        std::vector<glm::vec2> way = {};
        size_t next = 0;
        int place = -1;          // where he is or goes to
        int partner = -1;
        bool onPier = false, waits = false; // waits: for a train, he stays there
        float faces = 0.0f, left = 0.0f;    // where he looks to, and for how many seconds he does that
        float greeted = 0.0f, dodging = 0.0f, stuck = 0.0f, measure = 0.0f, sunlit = 1.0f, curious = 0.0f;
        float answer = 0.0f, toPlayer = 0.0f; // he was greeted: for so long he stops and turns to him
        bool answered = true;
        glm::vec2 dodge = glm::vec2(0.0f);
        std::vector<Boat::Obstacle> around = {};
        glm::vec2 at() const { return {body.position.x, body.position.z}; }
        bool isVisible() const { return doing != INSIDE; }
    };

    // the one they see
    struct Player{
        glm::vec3 position = glm::vec3(1e6f);
        glm::vec2 velocity = glm::vec2(0.0f), ahead = glm::vec2(0.0f, -1.0f);
        float half = 0.0f; // m to the front and the back, more on a horse
        bool greets = false;
    };
    // a place on a platform, looking at the rails
    struct Stand{ glm::vec2 position; float heading; };

    struct World{
        std::function<float(glm::vec2)> ground;
        std::function<const Village*(glm::ivec2)> village;
        // trees and rocks, not the houses
        std::function<void(glm::vec2, std::vector<Boat::Obstacle>&)> obstacles;
        std::function<bool(glm::vec2)> isBlocked; // for Footpaths, called from another thread
        std::function<float(glm::vec3)> sunlit;
        std::function<void(glm::vec2, std::vector<Stand>&)> stands;
    };

    People(const std::string& directory, float waterHeight, World world, unsigned int seed = std::random_device{}());
    ~People();

    // outside: 0..1, how many of them are not at home
    void update(float dt, glm::vec3 camera, const Player& player, float outside);

    // the shader has to be in use, with its matrices set. light: is called before each of them
    void draw(Shader& shader, const glm::mat4& viewProj, glm::vec3 camera, bool reflected, const std::function<void(const Person&)>& light);
    // everybody around that point
    void drawShadows(Shader& shader, glm::vec3 center, float radius);
    bool isAnybody(glm::vec3 center, float radius) const;

    // for the player, he can't walk through them
    void findObstacles(glm::vec2 p, float within, std::vector<Boat::Obstacle>& obstacles) const;

    struct Step{ glm::vec3 position; float strength; };
    bool stepped(Step& step);

    int count() const;   // of those one can see
    void forEach(const std::function<void(const Person&)>& f) const;
    bool busy() const;

    bool enabled = true;

private:
    struct Crowd{
        glm::vec2 center;
        std::vector<Village::Place> places;
        std::shared_ptr<const Footpaths> paths;
        std::future<std::shared_ptr<const Footpaths>> pending;
        std::vector<Person> people;
    };
    using Cell = std::pair<int, int>;

    Person create(Kind kind);
    void settle(Crowd& crowd, float outside);
    void move(Crowd& crowd, Person& person, float dt, const Player& player, float outside);
    void step(Person& person, float dt, const Player& player);
    void chooseGoal(Crowd& crowd, Person& person, float outside);
    bool goTo(Crowd& crowd, Person& person, int place);
    void arrive(Crowd& crowd, Person& person, float outside);
    void stand(Person& person, float heading, float seconds);
    void notice(Crowd& crowd, Person& person, float dt, const Player& player);
    float random(float from, float to){ return std::uniform_real_distribution<float>(from, to)(generator); }

    std::string directory;
    float waterHeight;
    World world;
    std::mt19937 generator;
    std::shared_ptr<const HorseModel::Data> data[KINDS];
    std::vector<GauchoPose::Clip> clips;
    std::unique_ptr<HorseModel> models[KINDS];
    std::map<Cell, Crowd> crowds;
    std::vector<Person> waiting; // for the train
    glm::vec2 station = glm::vec2(1e9f);
    float stationPause = 0.0f;
    std::vector<Step> steps;
    glm::vec3 camera = glm::vec3(0.0f);
};

#endif
