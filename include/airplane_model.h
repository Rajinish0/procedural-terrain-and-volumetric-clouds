#ifndef AIRPLANE_MODEL_H
#define AIRPLANE_MODEL_H

#include "lighting.h"
#include "model.h"
#include "shape_mesh.h"

/*
What the seaplane looks like: the model with its moving propeller and rudders, on floats instead of
the wheels.
*/
class AirplaneModel : public Model{
public:
    AirplaneModel(const std::string& path);

    // controls: elevator, aileron, rudder in [-1, 1]. The propeller turns between 0 (slowly) and 1
    void update(float dt, glm::vec3 controls, float propeller, bool running);
    void draw(Shader& shader, const glm::mat4& matrix);

    // where the surfaces are now, they follow the controls. In [-1, 1]
    glm::vec3 getRudders() const { return rudders; }

    // from the space of the model to the world
    static glm::mat4 matrix(glm::vec3 position, glm::quat orientation);

    // position lights and the landing light, they are only switched on when it gets dark
    static void addLights(Lighting& lighting, glm::vec3 position, glm::quat orientation, bool landingLight);

    // how a part of the model (by the start of its name) is currently moved, in model space
    glm::mat4 getPartTransform(const std::string& name) const;

private:
    struct Part{
        enum Type {ELEVATOR, RUDDER, LEFT_FLAPERON, RIGHT_FLAPERON, PROPELLER} type;
        size_t mesh;
        glm::vec3 pivot, axis;
    };
    std::vector<Part> parts; // in the same order as the meshes
    std::vector<bool> hidden; // the wheels
    glm::vec3 rudders = glm::vec3(0.0f);
    float propellerSpeed = 0.0f, // radians per second
          propellerAngle = 0.0f,
          propellerBlur  = 0.0f; // angle covered while the "shutter" is open
    int frame = 0;
    ShapeMesh floats, waterRudder;

    void findParts();
    void createFloats();
    void drawFloats(Shader& shader, const glm::mat4& matrix);
    glm::mat4 partTransform(const Part& part, float propellerOffset = 0.0f) const;
};

#endif
