#ifndef CLOUD_SYSTEM_H
#define CLOUD_SYSTEM_H


#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include "camera.h"
#include "funcs.h"
#include "compute_shader.h"
#include "shader.h"
#include "engine_consts.h"
#include "framebuffer.h"
#include "lighting.h"
#include "weather.h"

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

class CloudSystem{

public:
    CloudSystem(Camera& camera,
                ComputeShader& computeShader,
                glm::vec3 boundingRectDims,
                float nearPlane,
                float farPlane,
                float cloudHeight,
                glm::mat4 proj,
                glm::vec3 sunDirection,
                FrameBuffer& bgFBO,
                float densityThreshold = REngine::DENSITY_THRESHOLD,
                float scale            = REngine::SCALE,
                float weatherScale     = REngine::WEATHER_SCALE,
                float higherScale      = REngine::HIGHER_SCALE,
                float sigma            = REngine::SIGMA,
                float hg               = REngine::HG
                );

    void update(FrameBuffer& fbo);

    void draw(Shader& shader);

    void setLighting(const Lighting& lighting);

    // see DynamicSystem::getShadowTexture
    // size is half the width of the area, start how far behind the middle the shadow begins
    void setAirplaneShadow(GLuint texture, const glm::mat4& matrix, float size, float start, bool onWater);

    // see Weather::getBolt
    void setBolt(const std::vector<Weather::Segment>& bolt);
    float getCloudBottom() const { return cloudHeight - boundingRectDims.y / 2.0f; }
    float getCloudTop() const { return cloudHeight + boundingRectDims.y / 2.0f; }

    void addConfigParamsToImgui();

private:
    unsigned int compT, cloudT, cloudDistT, fogT;
    float planeShadowSize = REngine::PLANE_SHADOW_SIZE, planeShadowStart = 2.8f;
    bool planeShadowOnWater = false;
    float storm = 0.0f;
    ComputeShader compositeShader{"shaders/composite.glsl"};
    glm::vec3 boundingRectDims;
    Camera& camera;
    ComputeShader& computeShader;
    float cloudHeight;
    float densityThreshold,
          scale, weatherScale,
          higherScale, sigma, hg;
    FrameBuffer& fbo;
    GLuint weatherTextureId,
           detailTextureId,
           shapeTextureId;
    Plane plane;
    GLuint planeShadowT = 0;
    glm::mat4 planeShadowMat = glm::mat4(1.0f);

    // fills the three noise textures with shaders/cloud_noise.glsl
    void generateNoise();
    static GLuint createTarget(int width, int height, GLenum format);
    void setSharedUniforms(ComputeShader& shader);
};

#endif