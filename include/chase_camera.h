#ifndef CHASE_CAMERA_H
#define CHASE_CAMERA_H

#include <glm/glm.hpp>
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include "camera.h"

/*
Swings behind the player with some delay, so that you see it turn and climb, and keeps the horizon
level. Only the angles are smoothed: the player always stays at the same place on the screen.
Holding the right mouse button looks around. All angles are in radians.
*/
class ChaseCamera{
public:
    // yaw and pitch are where the player looks to, rate is how fast the camera follows
    void follow(Camera& camera, GLFWwindow* window, glm::vec3 target, float yaw, float pitch,
                float distance, float pull, float rate, float dt);

    // turns the camera around the player. It returns by itself after a while
    void lookAround(float yaw, float pitch);

    // jumps behind the player the next time
    void reset() { placed = dragging = false; }

    // looks from there to the target
    static void lookFrom(Camera& camera, glm::vec3 target, glm::vec3 offset);

private:
    void readMouse(GLFWwindow* window);

    float yaw = 0.0f, pitch = 0.0f,
          lookYaw = 0.0f, lookPitch = 0.0f, // added by the mouse
          sinceLook = 0.0f,
          pull = 0.0f; // extra distance
    bool placed = false, dragging = false;
    double dragX = 0.0, dragY = 0.0;
};

#endif
