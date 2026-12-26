#ifndef GROUND_H
#define GROUND_H

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <vector>
#include "shader.h"

/*
What the ground looks like from close by: one picture for each material, all of them painted here and
repeating without a seam. How they are mixed is in ground.glsl.
*/
class Ground{
public:
    enum Layer {GRASS, ROCK, PEBBLES, SAND, LAYERS}; // the same numbers as in ground.glsl
    static constexpr int SIZE = 512; // pixels

    Ground() = default;
    ~Ground();
    Ground(const Ground&) = delete;
    Ground& operator=(const Ground&) = delete;

    void create();

    // for shaders that include ground.glsl. The shader has to be in use
    void bind(Shader& shader) const;

    // r: brightness (0.5 on average), g: height, ba: slope * 0.5 + 0.5. No OpenGL needed
    static std::vector<glm::u8vec4> paint(int layer);

private:
    GLuint texture = 0;
};

#endif
