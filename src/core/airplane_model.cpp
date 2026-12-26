#include "airplane_model.h"
#include "engine_consts.h"
#include "rigid_body.h"

AirplaneModel::AirplaneModel(const std::string& path) : Model(path){
    findParts();
}

// The model looks towards -X, +Y is up and +Z is on its left.
// Names are French: helice = propeller, bol = its spinner, direction = rudder, profondeur = elevator
void AirplaneModel::findParts(){
    const std::pair<const char*, Part::Type> names[] = {
        {"helice", Part::PROPELLER}, {"bol", Part::PROPELLER},
        {"direction", Part::RUDDER},
        {"profondeur", Part::ELEVATOR}, {"trimprof", Part::ELEVATOR},
        {"flaperonG", Part::LEFT_FLAPERON}, {"flaperonD", Part::RIGHT_FLAPERON}
    };

    // the hinge goes along the front edge, from the foremost point at one end to that at the other
    auto hinge = [](const Mesh& mesh, int along){
        float low = 1e9f, high = -1e9f;
        for (const Vertex& v : mesh.verticies){
            low  = std::min(low,  v.position[along]);
            high = std::max(high, v.position[along]);
        }
        float margin = (high - low) * 0.1f;
        glm::vec3 a(1e9f), b(1e9f);
        for (const Vertex& v : mesh.verticies){
            if (v.position[along] < low  + margin && v.position.x < a.x) a = v.position;
            if (v.position[along] > high - margin && v.position.x < b.x) b = v.position;
        }
        return std::make_pair(a, glm::normalize(b - a));
    };

    glm::vec3 center(0.0f), elevatorPivot(0.0f), elevatorAxis = Z_AXIS;
    for (size_t i = 0; i < meshes.size(); ++i){
        for (auto& [name, type] : names){
            if (meshNames[i].rfind(std::string(name) + "_", 0) != 0) continue;
            Part part{type, i, glm::vec3(0.0f), X_AXIS};
            if (type != Part::PROPELLER)
                std::tie(part.pivot, part.axis) = hinge(meshes[i], type == Part::RUDDER ? 1 : 2);
            else if (std::string(name) == "bol"){
                // the tip of the spinner is exactly on the axis of the propeller
                center = meshes[i].verticies.front().position;
                for (const Vertex& v : meshes[i].verticies)
                    if (v.position.x < center.x) center = v.position;
            }
            if (std::string(name) == "profondeur"){
                elevatorPivot = part.pivot;
                elevatorAxis  = part.axis;
            }
            parts.push_back(part);
        }
    }
    // roue = wheel, cache = its cover, axe = what holds it. Floats take their place
    for (const std::string& name : meshNames){
        bool wheel = false;
        for (const char* start : {"roue", "cache", "intcache", "axe"}) wheel = wheel || name.rfind(start, 0) == 0;
        hidden.push_back(wheel);
    }
    for (Part& part : parts){
        if (part.type == Part::PROPELLER) part.pivot = center;
        if (part.type == Part::ELEVATOR){ // the trim tab is attached to the elevator
            part.pivot = elevatorPivot;
            part.axis  = elevatorAxis;
        }
    }
}

void AirplaneModel::update(float dt, glm::vec3 controls, float propeller, bool running){
    rudders += (controls - rudders) * (1.0f - std::exp(-9.0f * dt));

    // Slower than a real one, that would just be a transparent disc
    float wanted = running ? glm::two_pi<float>() * glm::mix(2.5f, 7.0f, propeller) : 0.0f;
    propellerSpeed += (wanted - propellerSpeed) * (1.0f - std::exp(-3.0f * dt));
    // more than half of the way to the next blade would look like turning backwards
    float step = std::min(propellerSpeed * dt, glm::radians(50.0f));
    propellerAngle = std::fmod(propellerAngle + step, glm::two_pi<float>());
    propellerBlur = step * 0.6f;
    ++frame;
}

glm::mat4 AirplaneModel::partTransform(const Part& part, float propellerOffset) const{
    float angle = 0.0f;
    switch (part.type){
        case Part::ELEVATOR:       angle =  rudders.x * glm::radians(22.0f); break;
        case Part::LEFT_FLAPERON:  angle =  rudders.y * glm::radians(18.0f); break;
        case Part::RIGHT_FLAPERON: angle = -rudders.y * glm::radians(18.0f); break;
        case Part::RUDDER:         angle = -rudders.z * glm::radians(24.0f); break;
        case Part::PROPELLER:      angle = propellerAngle + propellerOffset; break;
    }
    glm::mat4 m = glm::translate(glm::mat4(1.0f), part.pivot);
    m = glm::rotate(m, angle, part.axis);
    return glm::translate(m, -part.pivot);
}

glm::mat4 AirplaneModel::getPartTransform(const std::string& name) const{
    for (const Part& part : parts)
        if (meshNames[part.mesh].rfind(name + "_", 0) == 0)
            return partTransform(part);
    return glm::mat4(1.0f);
}

glm::mat4 AirplaneModel::matrix(glm::vec3 position, glm::quat orientation){
    glm::mat4 rot = glm::toMat4(orientation);
    glm::mat4 trans = glm::translate(glm::mat4(1.0f), position);
    glm::mat4 localRot = glm::rotate(glm::mat4(1.0f), glm::radians(-90.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    glm::mat4 localScale = glm::scale(glm::mat4(1.0f), glm::vec3(0.5f));
    return trans * rot * localRot * localScale;
}

void AirplaneModel::addLights(Lighting& lighting, glm::vec3 position, glm::quat orientation, bool landingLight){
    const float on = glm::smoothstep(0.35f, 0.75f, lighting.night);
    const glm::mat4 model = matrix(position, orientation);
    auto place = [&model](glm::vec3 p){ return glm::vec3(model * glm::vec4(p, 1.0f)); };

    // the strobe flashes twice in a row
    float t = std::fmod(lighting.time, 1.4f);
    float strobe = (t < 0.06f || (t > 0.18f && t < 0.24f)) ? 1.0f : 0.0f;

    // red is always on the left and green on the right, so others can see where it is going
    lighting.lampPos[0]   = place({-1.52f, 0.555f,  5.07f});
    lighting.lampColor[0] = on * glm::vec3(1.0f, 0.06f, 0.03f);
    lighting.lampPos[1]   = place({-1.52f, 0.555f, -5.07f});
    lighting.lampColor[1] = on * glm::vec3(0.04f, 1.0f, 0.22f);
    lighting.lampPos[2]   = place({ 2.75f, 1.26f,   0.0f});
    lighting.lampColor[2] = on * strobe * glm::vec3(2.4f, 2.5f, 2.8f);

    lighting.beamPos = place({-3.2f, -0.35f, 0.0f});
    lighting.beamDir = glm::normalize(orientation * glm::vec3(0.0f, -0.16f, -1.0f));
    lighting.beamStrength = landingLight ? 5.0f * on : 0.0f;
}

void AirplaneModel::createFloats(){
    using V = glm::vec3;
    constexpr float P = ShapeMesh::PAINT;
    const V white(0.60f, 0.62f, 0.62f), yellow(0.94f, 0.47f, 0.005f), grey(0.10f, 0.105f, 0.11f), metal(0.42f, 0.43f, 0.44f), black(0.015f);
    const float FRONT = -3.10f, LENGTH = 5.0f, STEP = 0.54f;

    // t goes from the bow to the stern
    auto x = [&](float t){ return FRONT + LENGTH * t; };
    auto wide = [](float t){
        const float bow = std::min(t / 0.30f, 1.0f);
        return 0.32f * std::sqrt(std::max(1.0f - (1.0f - bow) * (1.0f - bow), 0.02f)) * (1.0f - 0.62f * std::pow(std::max(t - 0.45f, 0.0f) / 0.55f, 1.6f));
    };
    auto deck = [](float t){ return -1.14f - 0.10f * std::pow(std::max(0.25f - t, 0.0f) / 0.25f, 2.0f) - 0.03f * t; };
    auto keel = [](float t, bool aft){
        if (aft) return -1.63f + 0.34f * std::pow((t - 0.54f) / 0.46f, 1.2f);
        return -1.72f + 0.40f * std::pow(std::max(0.32f - t, 0.0f) / 0.32f, 2.4f);
    };
    auto chine = [&](float t, bool aft){ return glm::mix(keel(t, aft), deck(t), t < 0.32f ? 0.26f + 0.30f * (0.32f - t) / 0.32f : 0.26f); };

    for (float side : {-1.0f, 1.0f}){
        const float middle = 1.0f * side;
        auto strip = [&](float t0, float t1, auto from, auto to, V color, V outside){
            auto at = [&](float u, float v){ const float t = glm::mix(t0, t1, u); return glm::mix(from(t), to(t), v); };
            const V n = glm::cross(at(0.51f, 0.5f) - at(0.49f, 0.5f), at(0.5f, 0.51f) - at(0.5f, 0.49f));
            const bool turned = glm::dot(n, outside) < 0.0f;
            floats.surface(14, 2, [&](float u, float v){ return at(u, turned ? 1.0f - v : v); }, [&](float, float){ return color; }, P);
        };
        for (bool aft : {false, true}){
            const float t0 = aft ? STEP : 0.0f, t1 = aft ? 1.0f : STEP;
            for (float s : {-1.0f, 1.0f}){
                auto bottom = [&](float t){ return V(x(t), keel(t, aft), middle); };
                auto corner = [&](float t){ return V(x(t), chine(t, aft), middle + s * wide(t) * 0.94f); };
                auto line = [&](float t){ return V(x(t), glm::mix(chine(t, aft), deck(t) - 0.05f, 0.45f), middle + s * wide(t) * 0.98f); };
                auto edge = [&](float t){ return V(x(t), deck(t) - 0.05f, middle + s * wide(t)); };
                auto top = [&](float t){ return V(x(t), deck(t), middle + s * wide(t) * 0.72f); };
                auto center = [&](float t){ return V(x(t), deck(t) + 0.012f, middle); };
                strip(t0, t1, bottom, corner, white, {0.0f, -1.0f, 0.3f * s});
                strip(t0, t1, corner, line, white, {0.0f, 0.0f, s});
                strip(t0, t1, line, edge, yellow, {0.0f, 0.0f, s});
                strip(t0, t1, edge, top, yellow, {0.0f, 1.0f, 0.5f * s});
                strip(t0, t1, top, center, grey, {0.0f, 1.0f, 0.0f});
                // the step, where the water comes off
                if (!aft){
                    const V a = bottom(STEP), b = corner(STEP), c(a.x, keel(STEP, true), middle), d(b.x, chine(STEP, true), b.z);
                    if (s > 0.0f) floats.quad(a, b, d, c, white, P); else floats.quad(c, d, b, a, white, P);
                }
                else {
                    const V a = bottom(1.0f), b = corner(1.0f), c = edge(1.0f), d(a.x, c.y, middle), e = top(1.0f), f = center(1.0f);
                    for (auto [p, q, r, o] : {std::make_tuple(a, b, c, d), std::make_tuple(d, c, e, f)})
                        if (s > 0.0f) floats.quad(o, r, q, p, white, P); else floats.quad(p, q, r, o, white, P);
                }
            }
        }
        floats.ball({FRONT + 0.03f, -1.27f, middle}, 0.075f, black, P); // bumper

        // --- struts to the fuselage, with wires and a step to climb in
        const V front(-2.00f, -0.60f, 0.34f * side), rear(-0.72f, -0.60f, 0.40f * side), a(-2.00f, -1.15f, middle), b(-0.62f, -1.15f, middle);
        floats.tube(front, a, 0.038f, 0.038f, metal, P);
        floats.tube(rear, b, 0.038f, 0.038f, metal, P);
        floats.tube(front + V(0.05f, 0.0f, 0.0f), b, 0.022f, 0.022f, metal, P);
        floats.box({-1.55f, -0.905f, 0.62f * side - 0.10f}, {-1.05f, -0.885f, 0.62f * side + 0.10f}, grey, P);
        for (float where : {-2.00f, -0.62f}) floats.ball({where, -1.15f, middle}, 0.055f, metal, P);
        for (float where : {-2.55f, 0.75f}){ // cleats
            floats.tube({where, -1.16f, middle}, {where, -1.08f, middle}, 0.018f, 0.018f, metal, P, 6);
            floats.tube({where - 0.07f, -1.08f, middle}, {where + 0.07f, -1.08f, middle}, 0.016f, 0.016f, metal, P, 6);
        }
    }
    for (float where : {-2.00f, -0.62f}) floats.tube({where, -1.17f, -1.0f}, {where, -1.17f, 1.0f}, 0.034f, 0.034f, metal, P);
    floats.tube({-2.0f, -1.17f, -1.0f}, {-0.62f, -1.17f, 1.0f}, 0.010f, 0.010f, metal, P, 5);
    floats.tube({-2.0f, -1.17f, 1.0f}, {-0.62f, -1.17f, -1.0f}, 0.010f, 0.010f, metal, P, 5);
    floats.upload();

    waterRudder.box({0.0f, -0.34f, -0.012f}, {0.20f, 0.04f, 0.012f}, metal, P);
    waterRudder.tube({0.0f, -0.10f, 0.0f}, {0.0f, 0.09f, 0.0f}, 0.022f, 0.022f, grey, P, 6);
    waterRudder.upload();
}

void AirplaneModel::drawFloats(Shader& shader, const glm::mat4& base){
    if (!floats.isReady()) createFloats();
    shader.setBool("painted", true);
    shader.setMatrix("model", base);
    floats.draw();
    const float steering = glm::clamp(rudders.y + rudders.z, -1.0f, 1.0f);
    for (float side : {-1.0f, 1.0f}){
        glm::mat4 m = glm::translate(base, {1.92f, -1.24f, side});
        shader.setMatrix("model", glm::rotate(m, -steering * glm::radians(28.0f), Y_AXIS));
        waterRudder.draw();
    }
    shader.setBool("painted", false);
    shader.setMatrix("model", base);
}

void AirplaneModel::draw(Shader& shader, const glm::mat4& base){
    shader.use();
    shader.setMatrix("model", base);
    drawFloats(shader, base);

    size_t next = 0;
    for (size_t i = 0; i < meshes.size(); ++i){
        if (hidden[i]) continue;
        if (next == parts.size() || parts[next].mesh != i){
            meshes[i].draw(shader);
            continue;
        }
        const Part& part = parts[next++];
        if (part.type == Part::PROPELLER){
            const int steps = 12;
            shader.setInt("blurSteps", steps);
            shader.setFloat("blurSeed", (float)(frame % 64));
            for (int k = 0; k < steps; ++k){
                shader.setInt("blurStep", k);
                shader.setMatrix("model", base * partTransform(part, -propellerBlur * k / steps));
                meshes[i].draw(shader);
            }
            shader.setInt("blurSteps", 1);
        }
        else {
            shader.setMatrix("model", base * partTransform(part));
            meshes[i].draw(shader);
        }
        shader.setMatrix("model", base);
    }
}
