#ifndef RAILWAY_MODELS_H
#define RAILWAY_MODELS_H

#include <glm/glm.hpp>
#include <vector>
#include "shape_mesh.h"
#include "track.h"

/*
What the railway looks like: the track with its walls, bridges, tunnels and stations, and the train.
No OpenGL needed, only for ShapeMesh::upload.
*/
namespace RailwayModels{
    // See railway_f.glsl. The color of BALLAST and STONE: position along the surface, and how dark it is there (0..1).
    // BODY gets its stripes from the height
    enum Material {PAINT, GLASS, LAMP, WOOD, METAL, BALLAST, STONE, BLACK, BODY, ROOF, TURF, TUBE, GLOW, INNER_RAIL, HOT}; // on HOT the snow melts

    constexpr float LOCOMOTIVE = 13.6f, COACH = 14.0f; // length with the couplings
    constexpr float BOGIE = 4.3f; // from the middle of a car to its wheels

    // the locomotive: radius of the wheels, where they are, and the rods that turn them
    constexpr float DRIVER = 0.80f, SMALL_WHEEL = 0.44f, CRANK = 0.31f, MAIN_ROD = 2.0f;
    constexpr float DRIVER_WHEELS[] = {-3.0f, -1.3f, 0.4f}, FRONT_WHEEL = -5.66f, TENDER_WHEELS[] = {3.05f, 4.35f, 5.65f};
    constexpr glm::vec3 FUNNEL(0.0f, 3.90f, -5.25f);

    struct Pier{ glm::vec2 position; float radius; }; // a boat or a horse could run into it

    // a piece of a tunnel where the ground would be in it: between two points on the rails
    struct Cut{ glm::vec3 a, b; };

    // Half of a station, from its middle to one end with a ramp. The next stretch has the other half
    struct Platform{
        static constexpr float HALF = 21.0f, IN = 1.72f, OUT = 5.02f, HIGH = 0.66f; // m, seen from the rails
        static constexpr int   PANELS = 7;
        glm::vec3 middle;       // on the rails
        glm::vec2 along, right; // away from the middle, and from the rails to the platform
        bool forwards;          // it lies in the direction of the stretch
        bool ramp;              // not where a tunnel begins
        float length, low;      // of the ramp, and where it ends, above the rails. It is straight, also where the track isn't
        bool reaches;           // from the ground around it, otherwise only from the track
        bool fences[PANELS + 1]; // at the back where it is high, the last one is at the ramp

        float top(float d) const; // above the rails, d from the middle
        // above the rails, for that place on the ground. A step that isn't quite as sharp as it looks. -1000 outside
        float heightAt(glm::vec2 p) const;
        // lines on the ground: fences, the waiting room, lamps and benches. radius in m
        struct Thing{ glm::vec2 a, b; float radius; };
        std::vector<Thing> things() const;
    };
    std::vector<Platform> platformsOf(const Stretch& stretch);

    // Seen from origin. The part of the material after the point tells where along the stretch it is, 0..0.49
    void buildTrack(const Stretch& stretch, glm::vec3 origin, ShapeMesh& mesh, std::vector<Pier>& piers, std::vector<Cut>& cuts);

    // They look towards -z, the rails are at y = 0
    void buildLocomotive(ShapeMesh& mesh);
    void buildCoach(ShapeMesh& mesh);
    // around the axle
    void buildWheels(ShapeMesh& driver, ShapeMesh& small);
    // side: from wheel to wheel. main: from the crank to the piston. piston: what goes to and fro
    void buildRods(ShapeMesh& side, ShapeMesh& main, ShapeMesh& piston);
}

#endif
