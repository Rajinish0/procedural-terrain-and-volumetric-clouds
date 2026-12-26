#ifndef WATER_SURFACE_H
#define WATER_SURFACE_H

#include <functional>
#include "camera.h"
#include "framebuffer.h"
#include "mesh.h"
#include "shader.h"
#include "wake.h"

/*
The water with everything it needs: the waves are a mesh around the camera, the picture of the scene
from below the surface is its reflection, and the scene itself is what you see through it.
*/
class WaterSurface{
public:
    Wake wake;
    bool visible = true;

    // the shader has to exist as long as this. noise: see funcs::genNoiseTexture
    WaterSurface(Shader& shader, float height, GLuint noise);
    ~WaterSurface();
    WaterSurface(const WaterSurface&) = delete;
    WaterSurface& operator=(const WaterSurface&) = delete;

    void update(float dt);

    // As large as the scene. drawScene is called with a mirrored camera, everything under water is clipped
    void drawReflection(Camera& camera, const FrameBuffer& scene, const std::function<void()>& drawScene);

    // The scene is what has been drawn until now. Uniforms that belong to others are already set
    void draw(Camera& camera, const FrameBuffer& scene, float time);

private:
    Shader& shader;
    float height;
    FrameBuffer reflection, refraction;
    GLuint noiseTexture;
    Texture normalMap;
    float moveFac = 0.0f; // of the ripples
    GLuint vao = 0, buffers[2] = {};
    int indexCount = 0;

    void createMesh();
};

#endif
