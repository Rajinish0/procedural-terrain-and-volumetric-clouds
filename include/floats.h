#ifndef FLOATS_H
#define FLOATS_H

#include <glm/glm.hpp>
#include <functional>
#include <vector>
#include "boat.h"
#include "rigid_body.h"

/*
What the floats of a seaplane do on the water. They carry it while it is slow. The faster it gets
the more it glides on top of the water, and at the end the wings carry it.
*/
class Floats{
public:
    // Without a depth there isn't any water. The time is the one of the waves
    struct Water{
        float height = 0.0f;
        std::function<float(glm::vec2)> depth;
        float time = 0.0f, waves = 1.0f;
        std::vector<Boat::Obstacle> obstacles;
    };
    Water water;

    static constexpr float KEEL = 1.72f, DRAFT = 0.30f; // below the position of the plane, and how deep it lies in the water

    // once per picture, before the plane moves
    void update(float dt);

    // close enough to touch it, then smaller steps are needed
    bool isNear(const RigidBody& body) const;

    // adds the forces of the water, and returns how the plane turns now.
    // rudders are the control surfaces as they are drawn, in [-1, 1]: elevator, aileron, rudder
    glm::vec3 touch(const RigidBody& body, glm::vec3 rudders, float dt, glm::vec3& acc, glm::vec3 spin);

    // never far below the surface, and not onto the land, through piers or through boats
    void stayAfloat(RigidBody& body) const;

    // On land it slides on them, and it can take off there too. It never gets below the ground: the slope of a mountain
    // leads it upwards, and where it stops it turns around and slides down again. Call it after the plane has moved
    void slideOnLand(RigidBody& body, glm::vec3 rudders, float dt);
    float sinceLand() const { return sinceGround; }
    // how hard it has hit the ground since the last call, m/s
    float takeBump() { const float b = bump; bump = 0.0f; return b; }

    bool isFloating() const { return sinceWater < 0.4f; }
    float sinceTouch() const { return sinceWater; }
    float getContact() const { return contact; } // 0..1, how much the floats touch the water
    float getSkim() const { return skim; } // the same, but also a little above the water
    float getRushing() const { return rushing; } // how loud the water rushes past the floats, 0..1

    // where a float hits the water (landing), or cuts through it and throws it out to a side
    struct Splash{ glm::vec3 position, velocity; float strength; bool landing; glm::vec3 out; float seconds; };
    bool splashed(Splash& splash);

private:
    float contact = 0.0f, sinceWater = 1e6f, impact = 0.0f, sinceGround = 1e6f, bump = 0.0f, skim = 0.0f, rushing = 0.0f;
    std::vector<Splash> splashes;
};

#endif
