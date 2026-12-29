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
#include "mountain_shade.h"
#include "plane.h"
#include "vehicle_shadow.h"
#include "weather.h"

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

class CloudSystem{

public:
    CloudSystem(Camera& camera,
                ComputeShader& computeShader,
                glm::vec3 boundingRectDims,
                float cloudHeight,
                float densityThreshold = REngine::DENSITY_THRESHOLD,
                float scale            = REngine::SCALE,
                float weatherScale     = REngine::WEATHER_SCALE,
                float higherScale      = REngine::HIGHER_SCALE,
                float sigma            = REngine::SIGMA,
                float hg               = REngine::HG
                );

    // the clouds, the fog and the sky for this scene, in the same size
    void update(const FrameBuffer& scene);

    void draw(Shader& shader);

    void setLighting(const Lighting& lighting);
    // finds out where the mountains keep the sun out of the haze, call it before setLighting
    void addMountainShade(Lighting& lighting);

    // start is how far behind the middle of the vehicle its shadow begins
    void setVehicleShadow(const VehicleShadow& shadow);
    // the one of the people around, nullptr when nobody is there
    void setCrowdShadow(const VehicleShadow* shadow) { crowdShadow = shadow; }

    // see Weather::getBolt
    void setBolt(const std::vector<Weather::Segment>& bolt);
    float getCloudBottom() const { return cloudHeight - boundingRectDims.y / 2.0f; }
    float getCloudTop() const { return cloudHeight + boundingRectDims.y / 2.0f; }

    void addConfigParamsToImgui();

private:
    GLuint compT = 0, cloudT = 0, cloudDistT = 0, fogT = 0;
    glm::ivec2 size = glm::ivec2(0), halfSize = glm::ivec2(0);
    void resize(glm::ivec2 size);
    float planeShadowSize = REngine::PLANE_SHADOW_SIZE;
    float storm = 0.0f;
    ComputeShader compositeShader{"shaders/composite.glsl"};
    glm::vec3 boundingRectDims;
    Camera& camera;
    ComputeShader& computeShader;
    float cloudHeight;
    float densityThreshold,
          scale, weatherScale,
          higherScale, sigma, hg;
    GLuint weatherTextureId,
           detailTextureId,
           shapeTextureId;
    Plane plane;
    MountainShade mountainShade;
    const VehicleShadow* crowdShadow = nullptr;
    GLuint planeShadowT = 0, planeShadowDepthT = 0;
    glm::mat4 planeShadowMat = glm::mat4(1.0f);

    // fills the three noise textures with shaders/cloud_noise.glsl
    void generateNoise();
    static GLuint createTarget(glm::ivec2 size, GLenum format);
    void setSharedUniforms(ComputeShader& shader);
};

#endif