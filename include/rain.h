#ifndef RAIN_H
#define RAIN_H

#include <glad/glad.h>
#include <glm/glm.hpp>
#include "camera.h"
#include "lighting.h"
#include "shader.h"

// The drops around the camera and their splashes, see rain_v.glsl and splash_v.glsl. Or snowflakes, see snow_v.glsl
class Rain{
public:
    Rain();
    ~Rain();
    Rain(const Rain&) = delete;
    Rain& operator=(const Rain&) = delete;

    // drift: the drops move along with the boat, otherwise they would come towards you very fast
    void update(float dt, float time, glm::vec3 drift);
    void setLighting(const Lighting& lighting);

    // on top of the finished picture. depthTexture belongs to the scene, fade 0 is black
    void draw(Camera& camera, glm::vec3 cameraVelocity, GLuint depthTexture, float fade);

private:
    Shader dropShader{"shaders/rain_v.glsl", "shaders/rain_f.glsl"}, splashShader{"shaders/splash_v.glsl", "shaders/rain_f.glsl"},
           flakeShader{"shaders/snow_v.glsl", "shaders/snow_f.glsl"};
    glm::vec3 velocity = {0.0f, -5.5f, 0.0f}, fallen = glm::vec3(0.0f);
    glm::vec3 snowVelocity = {0.0f, -1.0f, 0.0f}, snowFallen = glm::vec3(0.0f);
    float amount = 0.0f, snow = 0.0f; // 0..1
    float frameTime = 1.0f / 60.0f;

    void drawDrops(Camera& camera, glm::vec3 cameraVelocity);
    void drawFlakes(glm::vec3 cameraVelocity);
    GLuint vao = 0; // empty, there are no vertex buffers
};

#endif
