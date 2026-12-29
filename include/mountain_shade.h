#ifndef MOUNTAIN_SHADE_H
#define MOUNTAIN_SHADE_H

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <functional>
#include <vector>

/*
How high the shadow of the mountains reaches, on a coarse grid around the camera.
The haze and the fog below that height don't get any light from the sun.
*/
class MountainShade{
public:
    static constexpr int SIZE = 96;          // cells
    static constexpr float CELL = 25.0f;     // units
    static constexpr float NOWHERE = -60.0f; // below everything

    // ground: the height of the terrain at a place
    explicit MountainShade(std::function<float(glm::vec2)> ground) : ground(std::move(ground)){}

    // toLight: the direction of the sun or the moon
    void update(glm::vec2 middle, glm::vec3 toLight);

    // everything below this height is in the shade
    float heightAt(glm::vec2 p) const;
    // 0 in the shade .. 1 in the light, the same as sunInAir in mountain_shade.glsl
    float lightAt(glm::vec3 p) const;

    // copies it to the graphics card
    GLuint getTexture();
    // the middle of the first cell
    glm::vec2 getOrigin() const { return glm::vec2(first) * CELL; }

private:
    std::function<float(glm::vec2)> ground;
    glm::ivec2 first = glm::ivec2(1 << 28);
    std::vector<float> heights, shade;
    GLuint texture = 0;

    void moveTo(glm::ivec2 first);
};

#endif
