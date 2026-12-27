#include "weather.h"
#include <algorithm>
#include <cmath>

Weather::Weather(unsigned int seed)
    :generator(seed), untilChange(0.0f)
{
    untilChange = random(80.0f, 160.0f);
}

void Weather::set(float strength){
    wanted = strength;
    seconds = 1.2f;
    untilChange = random(160.0f, 340.0f);
}

void Weather::toggle(){
    seconds = 7.0f;
    const bool dry = wanted <= 0.0f;
    wanted = dry ? USUAL : 0.0f;
    untilChange = dry ? random(120.0f, 220.0f) : random(160.0f, 340.0f);
}

void Weather::toggleWinter(){
    winterWanted = (winterWanted < 0.0f ? winter : winterWanted) < 0.5f ? 1.0f : 0.0f;
}

void Weather::update(float dt, glm::vec2 player, glm::vec2 view, float cloud, const std::function<float(glm::vec2)>& ground){
    dt = glm::clamp(dt, 0.0f, 0.25f);
    if (winterWanted >= 0.0f){
        winter += glm::clamp(winterWanted - winter, -dt / WINTER_TIME, dt / WINTER_TIME);
        if (winter == winterWanted) winterWanted = -1.0f;
    }
    if (changing && (untilChange -= dt) <= 0.0f){
        const bool dry = wanted <= 0.0f;
        wanted = dry ? random(0.30f, 0.60f) : 0.0f;
        untilChange = dry ? random(100.0f, 200.0f) : random(160.0f, 340.0f);
        seconds = 15.0f;
    }
    // the clouds come before the rain and leave after it. A little rain needs many clouds too
    const float clouds = wanted > 0.0f ? std::min(0.45f + 0.7f * wanted, 1.0f) : 0.0f, step = dt / seconds;
    storm += glm::clamp(clouds - storm, rain > 0.02f ? -0.3f * step : -step, step);
    if (wanted < rain || storm > 0.8f * clouds) rain += glm::clamp(wanted - rain, -step, step);
    wet += glm::clamp((rain > 0.0f ? 1.0f : 0.0f) - wet, -dt / 70.0f, dt * rain / 5.0f);

    sinceStrike += dt;
    if (lightning && rain > THUNDERY && Lighting::freezing(winter) < 0.5f && (untilStrike -= dt) <= 0.0f){
        strike(player, view, cloud, ground, random(0.0f, 1.0f) < 0.7f);
        untilStrike = random(7.0f, 19.0f);
    }
    for (Coming& c : coming) c.delay -= dt;
}

// two pulses and a short afterglow. Not more, fast flickering is unpleasant
float Weather::getFlash() const{
    const float t = sinceStrike;
    if (t > FLASH_TIME) return 0.0f;
    const float second = t > 0.20f ? 0.7f * std::exp(-(t - 0.20f) * 9.0f) : 0.0f;
    return (glm::smoothstep(0.0f, 0.03f, t) * std::exp(-t * 11.0f) + second) * glm::smoothstep(FLASH_TIME, 0.6f, t);
}

bool Weather::hear(Thunder& thunder){
    for (size_t i = 0; i < coming.size(); ++i){
        if (coming[i].delay > 0.0f) continue;
        thunder = coming[i].thunder;
        coming.erase(coming.begin() + i);
        return true;
    }
    return false;
}

void Weather::strike(glm::vec2 player, glm::vec2 view, float cloud, const std::function<float(glm::vec2)>& ground, bool visible){
    // often where the player looks, otherwise most of them would be missed
    float angle = std::atan2(view.y, view.x);
    angle += random(0.0f, 1.0f) < 0.65f ? random(-0.45f, 0.45f) : random(-3.14f, 3.14f);
    const float distance = random(170.0f, 620.0f);
    const glm::vec2 p = player + distance * glm::vec2(std::cos(angle), std::sin(angle));
    strikePos = {p.x, cloud + 12.0f, p.y};
    sinceStrike = 0.0f;
    bolt.clear();

    if (visible){
        const glm::vec2 q = p + glm::vec2(random(-30.0f, 30.0f), random(-30.0f, 30.0f));
        std::vector<glm::vec3> points;
        addBranch(strikePos, {q.x, ground(q), q.y}, 16, 1.0f, points);
        for (int i = 0; i < 2; ++i){
            const glm::vec3 from = points[(size_t)random(3.0f, 10.0f)];
            const glm::vec3 to = from + glm::vec3(random(-38.0f, 38.0f), -random(0.3f, 0.7f) * (from.y - ground(q)), random(-38.0f, 38.0f));
            std::vector<glm::vec3> side;
            addBranch(from, to, 6, 0.35f, side);
        }
    }

    const bool close = distance < 330.0f;
    coming.push_back({distance / SOUND_SPEED, {glm::mix(1.0f, 0.4f, (distance - 170.0f) / 450.0f) * (visible ? 1.0f : 0.8f),
                                               random(0.88f, 1.08f), close}});
}

void Weather::addBranch(glm::vec3 from, glm::vec3 to, int parts, float bright, std::vector<glm::vec3>& points){
    points = {from};
    const float jag = glm::distance(from, to) / parts * 0.55f;
    glm::vec2 off(0.0f);
    for (int i = 1; i <= parts; ++i){
        const float t = (float)i / parts;
        off = off * 0.75f + glm::vec2(random(-jag, jag), random(-jag, jag));
        points.push_back(glm::mix(from, to, t) + glm::vec3(off.x, 0.0f, off.y) * (i == parts ? 0.0f : 1.0f));
        // branches get darker towards their end
        const float a = bright * (bright < 1.0f ? 1.0f - 0.7f * (t - 1.0f / parts) : 1.0f), b = bright * (bright < 1.0f ? 1.0f - 0.7f * t : 1.0f);
        if ((int)bolt.size() < MAX_SEGMENTS) bolt.push_back({glm::vec4(points[i - 1], a), glm::vec4(points[i], b)});
    }
}
