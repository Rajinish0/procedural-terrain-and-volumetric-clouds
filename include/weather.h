#ifndef WEATHER_H
#define WEATHER_H

#include <glm/glm.hpp>
#include <functional>
#include <random>
#include <vector>

/*
Showers that come and go. First the clouds close and it gets dark, then it rains, and there is
lightning unless it is only a drizzle.
*/
class Weather{
public:
    static constexpr int   MAX_SEGMENTS = 28;    // of a bolt, see composite.glsl
    static constexpr float USUAL = 0.45f;        // rain when it is switched on with the key
    static constexpr float THUNDERY = 0.25f;     // from that much rain on there is lightning
    static constexpr float FLASH_TIME = 0.9f;    // seconds
    static constexpr float SOUND_SPEED = 170.0f; // half of the real one, the thunder should be late

    struct Segment{ glm::vec4 a, b; }; // w: brightness
    struct Thunder{ float volume, pitch; bool close; };

    explicit Weather(unsigned int seed = std::random_device{}());

    bool changing = true;   // showers come by themselves
    bool lightning = true;
    float wanted = 0.0f;    // how much rain it changes to, 0..1

    void set(float rain); // changes to it at once, for the slider
    void toggle(); // starts a shower or ends it

    // How much of the rain there is at this height, it falls out of the lower side of the clouds
    static float rainAt(float height, float cloudBottom){
        return 1.0f - glm::smoothstep(cloudBottom - 2.0f, cloudBottom + 12.0f, height);
    }
    // 0 below the clouds, 1 above them where the sun shines
    static float aboveClouds(float height, float cloudBottom, float cloudTop){
        return glm::smoothstep(glm::mix(cloudBottom, cloudTop, 0.25f), glm::mix(cloudBottom, cloudTop, 0.85f), height);
    }

    // view is the direction in which the player looks, cloud the height of the lower side of the clouds
    void update(float dt, glm::vec2 player, glm::vec2 view, float cloud, const std::function<float(glm::vec2)>& ground);

    float getStorm() const { return storm; }
    float getRain() const { return rain; }
    float getWetness() const { return wet; } // of the ground, it dries slowly
    float getFlash() const;  // brightness of the lightning
    glm::vec3 getStrikePos() const { return strikePos; } // at the height of the clouds
    const std::vector<Segment>& getBolt() const { return bolt; } // empty when it stays inside of the clouds

    // true when a thunder arrives in this moment
    bool hear(Thunder& thunder);

    void strike(glm::vec2 player, glm::vec2 view, float cloud, const std::function<float(glm::vec2)>& ground, bool visible);

private:
    struct Coming{ float delay; Thunder thunder; };

    float random(float from, float to){ return std::uniform_real_distribution<float>(from, to)(generator); }
    void addBranch(glm::vec3 from, glm::vec3 to, int parts, float bright, std::vector<glm::vec3>& points);

    std::mt19937 generator;
    float storm = 0.0f, rain = 0.0f, wet = 0.0f;
    float seconds = 15.0f; // that a change takes
    float untilChange, untilStrike = 3.0f;
    float sinceStrike = 1e9f;
    glm::vec3 strikePos = glm::vec3(0.0f);
    std::vector<Segment> bolt;
    std::vector<Coming> coming;
};

#endif
