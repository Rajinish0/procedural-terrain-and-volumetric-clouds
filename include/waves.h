#ifndef WAVES_H
#define WAVES_H

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <cmath>
#include <string>

/*
Gentle waves of the fjords: a sum of a few sines. The water shaders and the boat use the same ones.
The speeds are whole turns per 1000 seconds, because the time starts again after that.
*/
struct Waves{
    static constexpr int COUNT = 4;

    // direction times 2 pi / length, turns per 1000 seconds, height
    static glm::vec4 get(int i){
        struct Wave{ float angle, length, turns, height; };
        constexpr Wave waves[COUNT] = {{0.4f, 22.0f, 262.0f, 0.100f}, {1.3f, 13.0f, 341.0f, 0.065f},
                                       {-0.5f, 8.5f, 421.0f, 0.040f}, {2.2f, 5.5f, 523.0f, 0.022f}};
        const Wave& w = waves[i];
        const float k = glm::two_pi<float>() / w.length;
        return {std::cos(w.angle) * k, std::sin(w.angle) * k, glm::two_pi<float>() * w.turns / 1000.0f, w.height};
    }

    // relative to calm water
    static float height(glm::vec2 p, float time, float strength = 1.0f){
        float sum = 0.0f;
        for (int i = 0; i < COUNT; ++i){
            const glm::vec4 w = get(i);
            sum += w.w * std::sin(w.x * p.x + w.y * p.y - w.z * time);
        }
        return sum * strength;
    }

    template <typename S>
    static void apply(const S& shader, float strength){
        for (int i = 0; i < COUNT; ++i)
            shader.setVec4("waves[" + std::to_string(i) + "]", get(i) * glm::vec4(1.0f, 1.0f, 1.0f, strength));
    }
};

#endif
