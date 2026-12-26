#ifndef SHIP_MODELS_H
#define SHIP_MODELS_H

#include <glm/glm.hpp>
#include "shape_mesh.h"

// The ships that sail between the villages, see Traffic. The boat of the player is in boat.cpp
namespace ShipModels{
    struct Shape{
        float length, width;
        glm::vec3 houseMin, houseMax, lantern; // see boat_f.glsl
    };
    constexpr Shape FERRY     = {19.0f, 5.2f, {-2.05f, 0.9f, -4.6f}, {2.05f, 3.6f, 6.4f}, {0.0f, 8.0f, -1.2f}};
    constexpr Shape FREIGHTER = {22.0f, 5.4f, {-2.0f, 1.0f, 5.6f}, {2.0f, 5.6f, 9.4f}, {0.0f, 7.8f, 4.6f}};
    constexpr Shape SAILBOAT  = {9.6f, 2.9f, {-0.85f, 0.6f, -1.5f}, {0.85f, 1.45f, 1.5f}, {0.0f, 2.4f, 2.4f}};

    void buildFerry(ShapeMesh& mesh);
    void buildFreighter(ShapeMesh& mesh);
    void buildSailboat(ShapeMesh& mesh);
}

#endif
