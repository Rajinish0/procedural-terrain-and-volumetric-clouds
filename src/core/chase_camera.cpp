#include "chase_camera.h"
#include "engine_consts.h"
#include <glm/gtc/constants.hpp>
#include <cmath>

float ChaseCamera::mouseSpeed = 1.0f;
bool ChaseCamera::reading = false;
double ChaseCamera::mouseX = 0.0, ChaseCamera::mouseY = 0.0;

void ChaseCamera::lookAround(float yaw, float pitch){
    const float limit = glm::radians(REngine::CAMERA_MAX_PITCH);
    lookYaw = std::remainder(lookYaw + yaw, glm::two_pi<float>());
    lookPitch = glm::clamp(this->pitch + lookPitch + pitch, -limit, limit) - this->pitch;
    sinceLook = 0.0f;
}

void ChaseCamera::keep(){
    yaw = std::remainder(yaw + lookYaw, glm::two_pi<float>());
    pitch += lookPitch;
    lookYaw = lookPitch = 0.0f;
}

void ChaseCamera::readMouse(GLFWwindow* window){
    // another program is in front
    if (!glfwGetWindowAttrib(window, GLFW_FOCUSED)){ reading = false; return; }
    if (glfwGetInputMode(window, GLFW_CURSOR) != GLFW_CURSOR_DISABLED){
        // hidden and not stopped by the edge of the screen. The menu shows it again
        glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
        reading = false;
    }
    double x, y;
    glfwGetCursorPos(window, &x, &y);
    if (reading && (x != mouseX || y != mouseY)){
        const float turn = REngine::MOUSE_LOOK_SPEED * speed * mouseSpeed;
        lookAround(glm::radians((float)(x - mouseX) * turn), glm::radians((float)(mouseY - y) * turn));
    }
    reading = true;
    mouseX = x;
    mouseY = y;
}

void ChaseCamera::follow(Camera& camera, GLFWwindow* window, glm::vec3 target, float wantedYaw, float wantedPitch,
                         float distance, float wantedPull, float rate, float dt){
    const float limit = glm::radians(REngine::CAMERA_MAX_PITCH);
    if (!placed){
        yaw = wantedYaw;
        pitch = wantedPitch;
        pull = wantedPull;
        lookYaw = lookPitch = 0.0f;
        placed = true;
    }
    auto approach = [dt](float rate){ return 1.0f - std::exp(-rate * dt); };
    yaw   += std::remainder(wantedYaw - yaw, glm::two_pi<float>()) * approach(rate);
    pitch += (wantedPitch - pitch) * approach(rate);
    pull  += (wantedPull - pull) * approach(1.5f);

    if (window) readMouse(window);
    sinceLook += dt;
    if (sinceLook > REngine::CAMERA_RETURN_TIME){
        // starts slowly
        float back = 2.5f * returns * glm::smoothstep(0.0f, 1.0f, sinceLook - REngine::CAMERA_RETURN_TIME);
        lookYaw   -= lookYaw * approach(back);
        lookPitch -= lookPitch * approach(back);
    }

    camera.setYaw(glm::degrees(yaw + lookYaw));
    camera.setPitch(glm::degrees(glm::clamp(pitch + lookPitch, -limit, limit)));
    camera.updateDirection();
    camera.position = target - camera.direction * (distance + pull);
}

void ChaseCamera::lookFrom(Camera& camera, glm::vec3 target, glm::vec3 offset){
    const glm::vec3 toTarget = -glm::normalize(offset);
    camera.position = target + offset;
    camera.setYaw(glm::degrees(std::atan2(toTarget.z, toTarget.x)));
    camera.setPitch(glm::degrees(std::asin(toTarget.y)));
    camera.updateDirection();
}
