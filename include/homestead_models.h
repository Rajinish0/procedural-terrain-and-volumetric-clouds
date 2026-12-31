#ifndef HOMESTEAD_MODELS_H
#define HOMESTEAD_MODELS_H

#include <glm/glm.hpp>
#include <vector>
#include "boat.h"
#include "shape_mesh.h"

/*
What the two places of the story look like: the wreck of the ship on the beach, and the meadow with
its fence, the open stable and the cabin. No OpenGL needed, only for ShapeMesh::upload.
*/
namespace HomesteadModels{
    enum Material {WOOD, CANVAS, IRON, HAY, LAMP, GLASS, STONE, TURF, WATER, PRINT}; // see homestead_f.glsl

    // All of them are seen from origin and stand on the ground of the terrain.
    // obstacles: what nobody can walk or sail through
    using Obstacles = std::vector<Boat::Obstacle>;
    void buildWreck(ShapeMesh& mesh, glm::vec3 origin, Obstacles& obstacles);
    // what lies in front of it on the sand, and the hooves of the horses that swam ashore
    void buildPrints(ShapeMesh& mesh, glm::vec3 origin);
    // chimney: where the smoke comes from
    void buildHome(ShapeMesh& mesh, glm::vec3 origin, Obstacles& obstacles, glm::vec3& chimney);
    void buildHorseshoe(ShapeMesh& mesh); // it hangs on a nail at 0 and looks to +z
}

#endif
