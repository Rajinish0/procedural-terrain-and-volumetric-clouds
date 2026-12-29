#include "chase_camera.h"
#include "engine_consts.h"
#include "imgui.h"
#include <glm/gtc/constants.hpp>
#include <cmath>

void ChaseCamera::lookAround(float yaw, float pitch){
    const float limit = glm::radians(REngine::CAMERA_MAX_PITCH);
    lookYaw = std::remainder(lookYaw + yaw, glm::two_pi<float>());
    lookPitch = glm::clamp(this->pitch + lookPitch + pitch, -limit, limit) - this->pitch;
    sinceLook = 0.0f;
}

void ChaseCamera::readMouse(GLFWwindow* window){
    bool pressed = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS;
    double x, y;
    if (pressed && !dragging){
        if (ImGui::GetCurrentContext() && ImGui::GetIO().WantCaptureMouse) return;
        // hidden and not stopped by the edge of the screen
        glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
        glfwGetCursorPos(window, &dragX, &dragY);
    }
    // maybe another camera has hidden it
    else if (!pressed && (dragging || glfwGetInputMode(window, GLFW_CURSOR) == GLFW_CURSOR_DISABLED))
        glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
    dragging = pressed;

    if (dragging){
        glfwGetCursorPos(window, &x, &y);
        lookAround(glm::radians((float)(x - dragX) * REngine::MOUSE_LOOK_SPEED),
                   glm::radians((float)(dragY - y) * REngine::MOUSE_LOOK_SPEED));
        dragX = x;
        dragY = y;
    }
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
    if (!dragging && sinceLook > REngine::CAMERA_RETURN_TIME){
        // starts slowly
        float back = 2.5f * glm::smoothstep(0.0f, 1.0f, sinceLook - REngine::CAMERA_RETURN_TIME);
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
