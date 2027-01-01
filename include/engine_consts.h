#ifndef RENGINE_CONSTS_H
#define RENGINE_CONSTS_H

#include <glm/glm.hpp>


#define X_AXIS glm::vec3(1.0f, 0.0f, 0.0f)
#define Y_AXIS glm::vec3(0.0f, 1.0f, 0.0f)
#define Z_AXIS glm::vec3(0.0f, 0.0f, 1.0f)

namespace REngine{
    // of the window at the start
    constexpr unsigned int WIDTH       = 800U;
    constexpr unsigned int HEIGHT      = 600U;
    constexpr float MAX_TERRAIN_HEIGHT = 128.0f;
    constexpr float DENSITY_THRESHOLD  = .600f;
    constexpr float SCALE 		       = .595005f;
    // constexpr float SCALE              = 2.604f;
    constexpr float WEATHER_SCALE      = .200f;
    constexpr float HIGHER_SCALE 	   =  8.0f;
    constexpr float SIGMA 		       = 1.178f;
    constexpr float HG			       = 0.119f;
    constexpr float WIND_SPEED         = 10.0f;
    constexpr float MAX_THROTTLE       = 198.0f;
    constexpr float ROLL_SPEED         = 32.175f;
    constexpr float YAW_SPEED          = 32.175f;
    constexpr float PITCH_SPEED        = 20.0f;
    constexpr float INDUCED_YAW_FACTOR = 0.055f;
    constexpr float STABILIZING_ROLL   = 0.5f;
    constexpr float ROLL_FACTOR        = 0.75f;

    // realistic flight, roughly an Aeroprakt A-22 with one unit = one meter. Angles in degrees
    constexpr float GRAVITY            = 9.81f;
    constexpr float CRUISE_SPEED       = 34.0f;  // level flight at half throttle
    constexpr float ENGINE_POWER       = 7.0f;   // acceleration at full throttle
    constexpr float THROTTLE_RATE      = 0.4f;   // how fast W/S move the throttle lever
    constexpr float LIFT_SLOPE         = 8.0f;   // angle of attack that adds the lift of level flight once more
    constexpr float STALL_ANGLE        = 16.0f;
    constexpr float AILERON_RATE       = 40.0f;  // degrees per second at cruise speed
    constexpr float ELEVATOR_RATE      = 26.0f;
    constexpr float RUDDER_RATE        = 9.0f;
    constexpr float MAX_CLIMB_ANGLE    = 45.0f;  // the camera can't look up or down further than this

    // the airplane as seen from the sun
    constexpr int   PLANE_SHADOW_RESOLUTION = 512;
    constexpr float PLANE_SHADOW_SIZE  = 6.2f;   // half the width of the area, the wings reach 5.1

    // chase camera
    constexpr float CAMERA_FOLLOW      = 2.4f;   // how fast it swings behind the plane, per second
    constexpr float CAMERA_DISTANCE    = 14.5f;
    constexpr float CAMERA_HEIGHT      = 2.0f;   // it looks at a point this far above the plane
    constexpr float CAMERA_RETURN_TIME = 2.5f;   // seconds without the mouse until it goes back
    constexpr float MOUSE_LOOK_SPEED   = 0.14f;  // degrees per pixel
    constexpr float CAMERA_MAX_PITCH   = 44.0f;

    constexpr float FAR_VIEW           = 900.0f;
    constexpr float NEAR_VIEW          = 0.1f;

    // The game begins at sunset, an hour takes 30 seconds. 15.3 is the sunny afternoon it had before
    constexpr float START_HOUR = 17.45f;
    // direction *towards* the sun in that afternoon, see SunPath in lighting.h for the rest of the day
    inline const glm::vec3 SUN_DIRECTION = glm::normalize(glm::vec3(-0.75f, 0.52f, -0.50f));
};

#endif