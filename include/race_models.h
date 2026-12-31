#ifndef RACE_MODELS_H
#define RACE_MODELS_H

#include <glm/glm.hpp>
#include <memory>
#include <string>
#include <vector>
#include "boat.h"
#include "circuit.h"
#include "shape_mesh.h"

/*
What a race looks like: the car, and what stands along the track. No OpenGL needed, only for ShapeMesh::upload.
*/
namespace RaceModels{
    // see race_f.glsl. PAINT: color.x makes it lighter. SIGNAL: color.x is the number of the lamp, DIGIT: of the segment. CLOTH: color.x is the distance from its pole
    enum Material {PAINT, STEEL, RUBBER, SEAT, HEADLAMP, TAILLAMP, WOOD, HAY, CLOTH, CHECKER, SIGNAL, DIGIT, ENGINE, MATTE};

    struct Car{ ShapeMesh body, front, back, steering; };
    // The middle is where Buggy::getPos is, it looks to -z. The wheels have their axle in x, the right ones are drawn
    // turned around. The car comes from a file, only the tires are made here. False when it can't be read
    bool buildCar(Car& car, const std::string& directory);
    // of the driver, in the car
    constexpr glm::vec3 STEERING(-0.249f, 0.455f, -0.13f), SEAT_AT(-0.249f, 0.02f, 0.36f);
    constexpr float STEERING_TILT = 0.55f; // radians

    struct Props{
        struct Part{ ShapeMesh mesh; glm::vec3 middle; float radius; }; // seen from middle
        std::vector<std::unique_ptr<Part>> parts; // the first one is the gate
        std::vector<Boat::Obstacle> obstacles;
    };
    void buildProps(Props& props, const Circuit& circuit);
}

#endif
