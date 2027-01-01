#ifndef LIGHTING_H
#define LIGHTING_H

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>
#include <string>
#include "engine_consts.h"

/*
The way of the sun across the sky: a tilted circle, with the moon always on the opposite side.
The phase is an angle: 0 sunrise, 90 noon, 180 sunset, 270 midnight.
The circle goes through REngine::SUN_DIRECTION in the afternoon.
*/
namespace SunPath{
    constexpr float MAX_ELEVATION = 50.0f; // degrees, at noon

    struct Axes{ glm::vec3 east, noon; };

    // phase in radians at which the sun is at REngine::SUN_DIRECTION
    inline float startPhase(){
        return glm::pi<float>() - std::asin(REngine::SUN_DIRECTION.y / std::sin(glm::radians(MAX_ELEVATION)));
    }

    // how far the sun has gone around the compass since it rose, 0..pi during the day
    inline float compassAngle(float phase){
        return std::atan2(std::sin(phase) * std::cos(glm::radians(MAX_ELEVATION)), std::cos(phase));
    }

    inline Axes axes(){
        const glm::vec3 d = REngine::SUN_DIRECTION;
        const float east = std::atan2(d.z, d.x) - compassAngle(startPhase());
        const float max = glm::radians(MAX_ELEVATION);
        return {glm::vec3(std::cos(east), 0.0f, std::sin(east)),
                glm::vec3(-std::sin(east) * std::cos(max), std::sin(max), std::cos(east) * std::cos(max))};
    }

    inline glm::vec3 direction(float phase){
        static const Axes a = axes();
        return a.east * std::cos(phase) + a.noon * std::sin(phase);
    }

    // horizontal unit vector (x, z) for an angle from compassAngle
    inline glm::vec2 compassDirection(float angle){
        static const Axes a = axes();
        const glm::vec2 east(a.east.x, a.east.z);
        return east * std::cos(angle) + glm::vec2(-east.y, east.x) * std::sin(angle);
    }

    /*
    The terrain stores for every point how high the mountains rise in these directions, evenly
    spread from sunrise to sunset. That is enough to know its shadow at any time of the day.
    */
    constexpr int HORIZONS = 11;
}

/*
Everything the shaders need to know about the light, the same for the whole scene.
All colors are linear HDR. shaders/common.glsl has the matching uniforms.
*/
struct Lighting{
    // the light that casts shadows: the sun, or the moon when the sun is down
    glm::vec3 direction = REngine::SUN_DIRECTION;
    glm::vec3 sunColor  = {3.60f, 2.85f, 2.05f};
    float strength      = 1.0f; // 0 when that light is at the horizon, there it changes between sun and moon

    glm::vec3 skyAmbient = {0.27f, 0.39f, 0.60f},
              skyZenith  = {0.060f, 0.17f, 0.43f},
              skyHorizon = {0.50f, 0.63f, 0.78f},
              sunGlow    = {1.00f, 0.62f, 0.32f},
              moonGlow   = glm::vec3(0.0f),
              twilight   = glm::vec3(0.0f), // along the horizon, on the side of the sun
              sunDisc    = {3.60f, 2.85f, 2.05f};
    glm::vec3 sunPosition = REngine::SUN_DIRECTION;
    float night = 0.0f; // 0..1
    float phase = SunPath::startPhase();
    float time  = 0.0f; // seconds, for animations

    // lights of the airplane, see Airplane::addLights
    glm::vec3 beamPos = glm::vec3(0.0f), beamDir = {0.0f, 0.0f, -1.0f};
    float beamStrength = 0.0f;
    glm::vec3 lampPos[3]   = {glm::vec3(0.0f), glm::vec3(0.0f), glm::vec3(0.0f)},
              lampColor[3] = {glm::vec3(0.0f), glm::vec3(0.0f), glm::vec3(0.0f)};

    // a signal flare, black when there is none
    glm::vec3 flarePos = glm::vec3(0.0f), flareColor = glm::vec3(0.0f);

    // lanterns on posts, see Targets. xyz and how bright they are, 0..1
    static constexpr int LANTERNS = 4;
    glm::vec4 lanterns[LANTERNS] = {};

    // northern lights, 0 = none
    float aurora = 0.0f;

    // bad weather, see Weather. strikePos is where the lightning is, at the height of the clouds
    // above: 1 when the camera is above the clouds, the weather is good there
    float storm = 0.0f, rain = 0.0f, wet = 0.0f, flash = 0.0f, above = 0.0f;
    glm::vec3 strikePos = glm::vec3(0.0f);

    // 0 summer .. 1 everything is white. Then there is snowfall instead of rain, see Weather
    float winter = 0.0f, snowfall = 0.0f;

    // The haze in the shade of a mountain does not glow, see MountainShade. While the light changes
    // between the sun and the moon there is no shade
    float shadeAmount = 0.0f, sunAtCamera = 1.0f;
    static constexpr float SHADE_CHANGE = -0.13f; // height of the sun
    glm::vec3 shadeDirection() const { return sunPosition.y > SHADE_CHANGE ? sunPosition : direction; }

    // fog that lies on the water, 0 = none. fogBottom is the height of the water
    float fog = 0.0f, fogBottom = 0.0f;

    // lighthouses, see Villages::addLights
    static constexpr int BEACONS = 3;
    glm::vec3 beaconPos[BEACONS] = {};
    float beaconStrength[BEACONS] = {};

    // where the next package has to go, a column of light above that village
    glm::vec3 targetPos = glm::vec3(0.0f);
    float targetStrength = 0.0f;

    // in the winter the sun stays low and is paler
    static Lighting at(float phase, float winter = 0.0f){
        struct Key{
            float elevation; // of the sun, in degrees
            glm::vec3 sun, ambient, zenith, horizon, glow, twilight;
            glm::vec3 evening; // the sunset is redder than the sunrise: more dust in the air
        };
        const glm::vec3 none(0.0005f);
        static const Key keys[] = {
            { 28.0f, {3.60f, 2.85f, 2.05f}, {0.270f, 0.390f, 0.600f}, {0.0600f, 0.1700f, 0.430f}, {0.500f, 0.630f, 0.780f}, {1.00f, 0.62f, 0.32f}, none, {1.00f, 1.00f, 1.00f}},
            { 12.0f, {3.50f, 2.30f, 1.20f}, {0.250f, 0.320f, 0.470f}, {0.0550f, 0.1400f, 0.360f}, {0.520f, 0.540f, 0.610f}, {1.25f, 0.65f, 0.27f}, {0.10f, 0.045f, 0.012f}, {1.04f, 0.88f, 0.68f}},
            {  4.0f, {3.00f, 1.25f, 0.38f}, {0.180f, 0.200f, 0.310f}, {0.0420f, 0.0880f, 0.235f}, {0.400f, 0.330f, 0.370f}, {1.60f, 0.62f, 0.18f}, {0.55f, 0.200f, 0.040f}, {1.14f, 0.73f, 0.48f}},
            { -1.0f, {2.00f, 0.50f, 0.10f}, {0.110f, 0.130f, 0.225f}, {0.0240f, 0.0520f, 0.150f}, {0.200f, 0.175f, 0.245f}, {1.10f, 0.36f, 0.09f}, {0.62f, 0.190f, 0.040f}, {1.22f, 0.68f, 0.45f}},
            { -7.0f, {0.60f, 0.10f, 0.02f}, {0.060f, 0.085f, 0.165f}, {0.0085f, 0.0200f, 0.062f}, {0.060f, 0.078f, 0.150f}, {0.10f, 0.04f, 0.02f}, {0.09f, 0.032f, 0.018f}, {1.35f, 0.80f, 0.70f}},
            {-14.0f, {0.60f, 0.10f, 0.02f}, {0.045f, 0.073f, 0.145f}, {0.0045f, 0.0105f, 0.034f}, {0.030f, 0.054f, 0.115f}, none, none, {1.00f, 1.00f, 1.00f}}
        };
        constexpr int COUNT = sizeof(keys) / sizeof(keys[0]);

        Lighting l;
        l.phase = phase;
        l.winter = winter;
        l.sunPosition = SunPath::direction(phase);
        float e = glm::degrees(std::asin(glm::clamp(l.sunPosition.y, -1.0f, 1.0f)));
        if (winter > 0.0f && e > 0.0f){
            // in the same direction, the terrain knows its shadows for these
            e *= 1.0f - 0.45f * winter;
            const glm::vec2 flat = glm::normalize(glm::vec2(l.sunPosition.x, l.sunPosition.z)) * std::cos(glm::radians(e));
            l.sunPosition = {flat.x, std::sin(glm::radians(e)), flat.y};
        }

        int i = 0;
        while (i < COUNT - 2 && e < keys[i + 1].elevation) ++i;
        const Key &a = keys[i], &b = keys[i + 1];
        const float f = glm::clamp((a.elevation - e) / (a.elevation - b.elevation), 0.0f, 1.0f);
        // in proportions and not in amounts, that is how we see brightness
        auto mix = [f](glm::vec3 x, glm::vec3 y){ return x * glm::pow(y / x, glm::vec3(f)); };

        l.sunDisc    = mix(a.sun, b.sun);
        l.sunDisc    = glm::mix(l.sunDisc, glm::vec3(1.10f, 0.99f, 0.86f) * brightness(l.sunDisc), 0.45f * winter * glm::smoothstep(3.0f, 16.0f, e))
                     * (1.0f - 0.30f * winter); // the eye gets used to all the snow
        l.skyAmbient = mix(a.ambient, b.ambient);
        l.skyZenith  = mix(a.zenith, b.zenith);
        l.skyHorizon = mix(a.horizon, b.horizon);
        l.sunGlow    = mix(a.glow, b.glow);
        l.twilight   = mix(a.twilight, b.twilight);
        l.night      = glm::smoothstep(3.0f, -10.0f, e);
        if (std::cos(phase) < 0.0f){ // after noon. At noon and at midnight it makes no difference
            const glm::vec3 red = mix(a.evening, b.evening), alittle = glm::pow(red, glm::vec3(0.45f));
            l.sunDisc    *= red;
            l.sunGlow    *= red;
            l.twilight   *= red * 1.08f;
            l.skyHorizon *= alittle;
            l.skyAmbient *= glm::pow(red, glm::vec3(0.2f));
        }

        const float moon = glm::smoothstep(1.0f, 14.0f, -e);
        l.moonGlow = glm::vec3(0.085f, 0.120f, 0.190f) * moon;
        if (e > 0.0f){
            l.direction = l.sunPosition;
            l.strength  = glm::smoothstep(0.0f, 7.0f, e);
            l.sunColor  = l.sunDisc * l.strength;
        }
        else {
            l.direction = -l.sunPosition;
            l.strength  = moon;
            l.sunColor  = glm::vec3(0.30f, 0.42f, 0.66f) * moon;
        }
        return l;
    }

    // Northern lights come and go in the course of some minutes, but only when it is really dark
    void addAurora(float strength){
        const float turn = time / 1000.0f * glm::two_pi<float>(); // the time starts again after 1000 seconds
        const float wave = 0.62f + 0.26f * std::sin(turn * 5.0f + 1.2f) + 0.12f * std::sin(turn * 13.0f);
        aurora = strength * wave * glm::smoothstep(0.75f, 1.0f, night);
        skyAmbient += glm::vec3(0.006f, 0.030f, 0.016f) * aurora;
    }

    static float brightness(glm::vec3 c){ return glm::dot(c, glm::vec3(0.2126f, 0.7152f, 0.0722f)); }

    // 0: it rains, 1: it snows
    static float freezing(float winter){ return glm::smoothstep(0.30f, 0.50f, winter); }

    // under thick clouds everything is gray, and there are hardly any shadows. Call it last
    void addStorm(float storm, float rain, float above = 0.0f){
        const float cold = freezing(winter);
        this->storm = storm;
        this->rain = rain * (1.0f - cold);
        snowfall = rain * cold;
        this->above = above;
        storm *= 1.0f - above;
        const float horizon = brightness(skyHorizon), zenith = brightness(skyZenith);
        skyAmbient = glm::mix(skyAmbient, glm::vec3(0.88f, 0.98f, 1.06f) * brightness(skyAmbient) * glm::mix(0.66f, 1.20f, cold), storm); // the clouds are lighter when it snows
        skyHorizon = glm::mix(skyHorizon, glm::vec3(0.86f, 0.98f, 1.06f) * horizon * glm::mix(0.46f, 0.95f, cold), storm);
        skyZenith  = glm::mix(skyZenith,  glm::vec3(0.86f, 0.98f, 1.06f) * glm::mix(zenith, horizon, 0.3f) * glm::mix(0.42f, 0.85f, cold), storm);
        const float left = 1.0f - 0.95f * storm;
        sunGlow  *= left;
        moonGlow *= left;
        twilight *= left;
        aurora   *= 1.0f - storm;
        sunColor *= 1.0f - 0.88f * storm;
        strength *= 1.0f - 0.85f * storm;
    }

    // how foggy it is at that time: it builds up at night, is thickest after sunrise and thin from noon on
    static float mist(float phase){
        const float morning = glm::radians(12.0f);
        float d = std::remainder(phase - morning, glm::two_pi<float>());
        d /= glm::radians(d > 0.0f ? 48.0f : 80.0f); // the sun dissolves it faster than it came
        return 0.50f + 0.50f * std::exp(-d * d);
    }

    // for Shader and ComputeShader, which has to be in use
    template <typename S>
    void apply(const S& shader) const{
        shader.setVec3("sunDirection", direction);
        shader.setVec3("sunColor", sunColor);
        shader.setFloat("lightStrength", strength);
        shader.setVec3("skyAmbient", skyAmbient);
        shader.setVec3("skyZenith", skyZenith);
        shader.setVec3("skyHorizon", skyHorizon);
        shader.setVec3("sunGlow", sunGlow);
        shader.setVec3("moonGlow", moonGlow);
        shader.setVec3("twilight", twilight);
        shader.setVec3("sunDisc", sunDisc);
        shader.setVec3("sunPosition", sunPosition);
        shader.setFloat("night", night);
        shader.setFloat("shadeAmount", shadeAmount);
        shader.setFloat("sunAtCamera", sunAtCamera);
        shader.setFloat("time", time);
        shader.setVec3("beamPos", beamPos);
        shader.setVec3("beamDir", beamDir);
        shader.setFloat("beamStrength", beamStrength);
        shader.setFloat("fog", fog);
        shader.setFloat("storm", storm * (1.0f - above));
        shader.setFloat("rain", rain);
        shader.setFloat("wet", wet);
        shader.setFloat("flash", flash);
        shader.setFloat("winter", winter);
        shader.setFloat("snowfall", snowfall);
        shader.setVec3("strikePos", strikePos);
        shader.setVec3("flarePos", flarePos);
        shader.setVec3("flareColor", flareColor);
        shader.setFloat("auroraStrength", aurora);
        shader.setFloat("fogBottom", fogBottom);
        for (int i = 0; i < 3; ++i){
            const std::string index = "[" + std::to_string(i) + "]";
            shader.setVec3("lampPos" + index, lampPos[i]);
            shader.setVec3("lampColor" + index, lampColor[i]);
        }

        for (int i = 0; i < LANTERNS; ++i) shader.setVec4("lanterns[" + std::to_string(i) + "]", lanterns[i]);

        shader.setVec3("targetPos", targetPos);
        shader.setFloat("targetStrength", targetStrength);
        for (int i = 0; i < BEACONS; ++i){
            const std::string index = "[" + std::to_string(i) + "]";
            shader.setVec3("beaconPos" + index, beaconPos[i]);
            // a lighthouse has one slow beam. The time starts again after 1000 seconds,
            // that is after full turns
            const float angle = time / 25.0f * glm::two_pi<float>() + beaconPos[i].x; // every one is different
            shader.setVec3("beaconDir" + index, glm::normalize(glm::vec3(std::cos(angle), -0.012f, std::sin(angle))));
            shader.setFloat("beaconStrength" + index, beaconStrength[i]);
        }

        // the sky turns together with the sun
        const glm::vec3 east = SunPath::direction(0.0f), noon = SunPath::direction(glm::half_pi<float>());
        const glm::vec3 now = SunPath::direction(phase), later = SunPath::direction(phase + glm::half_pi<float>());
        const glm::vec3 pole = glm::cross(east, noon);
        shader.setMatrix("starRotation", glm::mat4(glm::mat3(east, noon, pole) * glm::transpose(glm::mat3(now, later, pole))));
    }

    // how much each of the stored horizons counts for the current direction of the light
    void horizonWeights(float (&weights)[SunPath::HORIZONS]) const{
        const float angle = SunPath::compassAngle(direction == sunPosition ? phase : phase + glm::pi<float>());
        const float x = glm::clamp(angle / glm::pi<float>(), 0.0f, 1.0f) * (SunPath::HORIZONS - 1);
        for (int i = 0; i < SunPath::HORIZONS; ++i)
            weights[i] = std::max(1.0f - std::fabs(x - i), 0.0f);
    }
};

// The clock of the world
class DayCycle{
public:
    float minutesPerDay = 12.0f;
    bool running = true;

    float getPhase() const { return phase; }
    float getHours() const { return std::fmod(phase / glm::two_pi<float>() * 24.0f + 6.0f, 24.0f); }
    void setHours(float hours){
        setPhase((hours - 6.0f) / 24.0f * glm::two_pi<float>());
        skip = 0.0f;
    }
    bool isDay() const { return phase < glm::pi<float>(); }

    // time lapse to a nice time of the night, or of the next day
    void skipAhead(){
        const bool day = skip > 0.0f ? !skipToDay : isDay();
        skipToDay = !day;
        const float target = SunPath::startPhase() - glm::half_pi<float>() + (day ? glm::pi<float>() : 0.0f);
        skip = std::fmod(target - phase + 2.0f * glm::two_pi<float>(), glm::two_pi<float>());
    }

    void update(float dt){
        dt = glm::clamp(dt, 0.0f, 0.25f);
        if (skip > 0.0f){
            // slows down at the end, and for the sunset
            const float height = std::fabs(SunPath::direction(phase).y);
            const float speed = glm::mix(0.075f, 0.9f, glm::smoothstep(0.14f, 0.36f, height));
            float step = std::min(std::min(0.05f + skip * 1.2f, speed) * dt, skip);
            skip -= step;
            setPhase(phase + step);
        }
        else if (running)
            setPhase(phase + glm::two_pi<float>() * dt / (std::max(minutesPerDay, 0.1f) * 60.0f));
    }

private:
    float phase = SunPath::startPhase();
    float skip = 0.0f; // angle still to go
    bool skipToDay = false;

    void setPhase(float p){
        phase = std::fmod(p, glm::two_pi<float>());
        if (phase < 0.0f) phase += glm::two_pi<float>();
    }
};

#endif
