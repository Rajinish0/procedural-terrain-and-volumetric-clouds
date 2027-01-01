#ifndef HORSE_POSE_H
#define HORSE_POSE_H

#include <glm/glm.hpp>
#include <functional>
#include <vector>
#include "horse_model.h"

/*
How a horse moves its legs. There are no recorded animations: every hoof is set down on the ground
where the horse will need it and stays there until it is lifted again, and the leg follows. The order
and the rhythm of the hooves come from the speed: walk, trot or gallop.
When it stands still and its mouth reaches the water, it drinks.
No OpenGL needed.
*/
class HorsePose{
public:
    enum Leg {HIND_LEFT, HIND_RIGHT, FRONT_LEFT, FRONT_RIGHT, LEGS};
    enum Gait {WALK, TROT, GALLOP};
    static constexpr float GULP = 0.72f; // seconds

    struct Body{
        glm::vec3 position = glm::vec3(0.0f); // on the ground below the middle
        float heading = 0.0f;                 // radians, 0 looks towards -z, to the right
        float speed = 0.0f;                   // forwards
        float turn = 0.0f;                    // radians per second, to the right
        float slope = 0.0f, tilt = 0.0f;      // of the ground in radians: up in front, down on the right side
        float water = -1e6f, calm = -1e6f;    // height of the water in front of it, with and without waves
        bool rider = true;
        bool alert = true;                    // somebody rides it or calls it, so it doesn't graze
        float petted = 0.0f;                  // somebody strokes its neck: -1 on its left side, 1 on the right
        float watch = 0.0f, wary = 0.0f;      // looks at something: radians to the right, and how high its head is, 0..1
    };
    struct Step{ glm::vec3 position; float strength, ago; }; // a hoof that touched the ground, some seconds ago
    using Ground = std::function<float(glm::vec2)>;

    explicit HorsePose(const std::vector<HorseModel::Bone>& bones);

    // stands still at that place
    void place(const Body& body, const Ground& ground);
    void update(float dt, const Body& body, const Ground& ground);

    // for every bone: from where it was in the model to where it is now, relative to getModel(body)
    // the same, but both reins end there in the world, in the hand of somebody else
    std::vector<glm::mat4> getMatrices(const Body& body, glm::vec3 reins) const;
    const std::vector<glm::mat4>& getMatrices() const { return matrices; }
    // the tips of the hair lag behind, see HorseModel::draw
    glm::vec3 getHair() const { return hair; }
    static glm::mat4 getModel(const Body& body);

    bool stepped(Step& step);
    bool gulped(); // it has just swallowed some water

    // 0 the head is up .. 1 the lips are in the water
    float getDrinking() const { return glm::smoothstep(0.0f, 1.0f, lowered); }
    // 1 .. 0, the mouth is still wet after that
    float getDripping() const { return drinks ? 0.0f : dripping; }
    glm::vec3 getLips(const Body& body) const;

    Gait getGait() const { return gait; }
    float getCycle() const { return cycle; }
    // the ground below a hoof, and is it in the air?
    glm::vec3 getHoof(int leg) const { return feet[leg].at; }
    bool isLifted(int leg) const { return feet[leg].swinging; }
    // the rider pats its neck. False while he has no hand free
    bool pat();
    static constexpr float PATS = 2.3f; // seconds
    // the rider raises his hand to greet somebody
    void wave() { if (waving > WAVE) waving = 0.0f; }
    bool isWaving() const { return waving < WAVE; }
    static constexpr float WAVE = 2.2f;
    // for the next update: he looks that far to the right, in radians
    void look(float side) { wantedLook = glm::clamp(side, -1.1f, 1.1f); }

    // where a point of the skin is now, in the world. rest: where it is in the model
    glm::vec3 getSkin(const Body& body, const std::string& bone, glm::vec3 rest) const;
    // where that joint is now, in the world
    glm::vec3 getJoint(const Body& body, const std::string& name) const;

private:
    struct Foot{
        glm::vec3 at = glm::vec3(0.0f), from = glm::vec3(0.0f), to = glm::vec3(0.0f); // world, on the ground
        float slope = 0.0f;      // of the ground there
        bool swinging = false;
        float swing = 0.0f, duration = 0.4f; // 0..1, seconds
        float stand = 0.0f;      // 0..1, how much of the time on the ground is over
        float lift = 0.0f;
    };

    float period(float speed) const; // seconds for a full round of all legs
    void moveFeet(float dt, const Body& body, const Ground& ground);
    void land(int leg, const Body& body, const Ground& ground, float after);
    glm::vec3 home(int leg) const;   // where the hoof stands when nothing moves, in the model

    void solve(const Body& body, const Ground& ground);
    void solveNeck(const Body& body, const Ground& ground, const glm::mat3& ribs, const float raise[4], const float aside[4]);
    void solveFront(int leg, const Body& body);
    void solveHind(int leg, const Body& body);
    void solveRider(const Body& body);
    void setBone(int bone, glm::vec3 position, const glm::mat3& rotation);
    int find(const char* name) const;

    std::vector<HorseModel::Bone> bones;
    std::vector<glm::vec3> joints;
    std::vector<glm::mat3> turns;
    std::vector<glm::mat4> matrices;
    std::vector<Step> steps;

    Foot feet[LEGS];
    Gait gait = WALK;
    float offsets[LEGS] = {0.0f, 0.5f, 0.25f, 0.75f}; // when their turn is in the cycle
    float cycle = 0.0f, time = 0.0f;
    float duty = 0.62f;      // how much of the cycle a hoof stays on the ground
    float moving = 0.0f, trotting = 0.0f, galloping = 0.0f; // 0..1
    float grazing = 0.0f, idle = 0.0f;
    float lowered = 0.0f, dripping = 0.0f, gulp = 0.0f; // drinking
    float lowest = 0.0f;     // that far down the mouth can go, in the model
    glm::vec3 target = glm::vec3(0.0f); // where it drinks, in the model
    float bottom = -1e6f;    // height of the ground there
    bool drinks = false, reaches = false, swallowed = false;
    float bend = 0.0f;       // to the side, in curves
    float watching = 0.0f, raised = 0.0f;
    float enjoys = 0.0f, friendly = 0.0f; // 0..1 while it is petted, and the side where that is
    float patting = 100.0f, waving = 100.0f; // seconds since that began
    float wantedLook = 0.0f, looking = 0.0f;
    float braking = 0.0f, lastSpeed = 0.0f;
    float pitch = 0.0f, bob = 0.0f;
    glm::vec3 hair = glm::vec3(0.0f), hairVelocity = glm::vec3(0.0f);

    // indices of the bones
    int pelvis, loin, chest, neck[3], head, tail[4], ear[2];
    struct LegBones{ int b[6]; } legs[LEGS];
    int hips, waist, breast, face;
    struct ArmBones{ int upper, lower, hand, thigh, calf, foot; } sides[2];
};

#endif
