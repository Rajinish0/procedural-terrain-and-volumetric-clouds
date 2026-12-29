#ifndef VEHICLE_SHADOW_H
#define VEHICLE_SHADOW_H

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <functional>
#include "engine_consts.h"

/*
The sun is so far away that its light is parallel: whatever is behind the silhouette of the airplane
or the boat, as seen from the sun, is in its shadow. composite.glsl looks that up for every pixel.
The depth tells where the vehicle ends, so it doesn't shade itself but everything that touches it.
*/
class VehicleShadow{
public:
    explicit VehicleShadow(int resolution = REngine::PLANE_SHADOW_RESOLUTION);
    ~VehicleShadow();
    VehicleShadow(const VehicleShadow&) = delete;
    VehicleShadow& operator=(const VehicleShadow&) = delete;

    // size is half the width of the area around the center
    void draw(glm::vec3 center, float size, glm::vec3 sunDirection,
              const std::function<void(const glm::mat4& view, const glm::mat4& proj)>& drawVehicle);

    GLuint getTexture() const { return texture; } // the silhouette is in the alpha channel
    GLuint getDepth() const { return depth; } // of the side that looks away from the sun, 0 outside
    const glm::mat4& getMatrix() const { return matrix; } // looks along the sunlight
    float getSize() const { return size; }

private:
    GLuint fbo = 0, texture = 0, depth = 0;
    glm::mat4 matrix = glm::mat4(1.0f);
    float size = 1.0f;
    int resolution;
};

#endif
