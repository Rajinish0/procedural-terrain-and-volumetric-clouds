#ifndef GRASS_H
#define GRASS_H

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <functional>
#include "camera.h"
#include "endless_terrain.h"
#include "shader.h"

/*
The blades of grass and the flowers around the camera. Nothing is stored for them: grass_v.glsl makes
them up from their number, looks up the ground below them in the terrain and leaves out the ones that
would stand on rock, sand or paths. Further away the ground itself looks like grass, see ground.glsl.
*/
class Grass{
public:
    static constexpr float RADIUS = 62.0f;   // they get shorter towards this distance
    static constexpr float PATCH  = 10.0f;   // drawn at once, SCALE is a multiple of it
    static constexpr float BLADES_UNTIL = 15.0f; // bent blades, simple triangles further away
    static constexpr int TUFTS = 650, FLOWERS = 130; // in a patch

    explicit Grass(float waterHeight) :waterHeight(waterHeight) {}
    ~Grass();
    Grass(const Grass&) = delete;
    Grass& operator=(const Grass&) = delete;

    // the shader has to be in use, with everything set that it shares with the terrain
    // railway: where the track is in a patch, see Railway::trackIn
    void draw(Shader& shader, EndlessTerrain& terrain, const Camera& camera, const glm::mat4& viewProj,
              const std::function<glm::vec4(glm::vec2)>& railway);

    // the part of the tufts that is left at a distance, the same as in grass_v.glsl
    static float left(float distance);

    bool enabled = true;

private:
    float waterHeight;
    GLuint VAO = 0; // OpenGL wants one, even without any attributes
};

#endif
