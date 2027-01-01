#include <gtest/gtest.h>
#include <memory>
#include "airplane.h"
#include <iostream>
#include <filesystem>
#include "mock_audio_manager.h"
#include "empty_context.h"

constexpr char *AIRCRAFT_MODEL = "../models/plane/a22.obj";
constexpr char *AIRDROP_MODEL = "../models/air_drop/air_drop.obj";
constexpr char *AIRCRAFT_SOUND = "../audio/aircraft.wav";
constexpr char* AIRDROP_SOUND = "../audio/parachute.wav";


class AirplaneTest : public EmptyContext{
protected:
    std::shared_ptr<MockAudioManager> mockAudio;

    void SetUp() override 
    {
        // EmptyContext::SetUp();
        mockAudio = std::make_shared<MockAudioManager>();
    }

    Airplane createAirplane() {
        AirplaneParameters params {
            AIRCRAFT_MODEL,
            AIRDROP_MODEL,
            AIRCRAFT_SOUND,
            AIRDROP_SOUND,
            mockAudio
        };
        return Airplane(params);

    }
};

GLFWwindow *EmptyContext::window = nullptr;

TEST_F(AirplaneTest, InitializesWithCorrectDefaults) {
    EXPECT_CALL(*mockAudio, play2D(AIRCRAFT_SOUND, true)).Times(0);
    Airplane airplane = createAirplane();
    EXPECT_EQ(airplane.getTotalForce().z < 0.0f, true);
}

// it used to roar while the game was still loading
TEST_F(AirplaneTest, EngineIsSilentUntilItIsNeeded) {
    EXPECT_CALL(*mockAudio, play2D(AIRCRAFT_SOUND, true)).Times(0);
    Airplane airplane = createAirplane();
    airplane.setEngineSound(0.0f, 1.0f);
    ::testing::Mock::VerifyAndClearExpectations(mockAudio.get());

    EXPECT_CALL(*mockAudio, play2D(AIRCRAFT_SOUND, true)).Times(1);
    airplane.setEngineSound(0.5f, 1.0f);
    airplane.setEngineSound(0.0f, 1.0f);
    airplane.setEngineSound(1.0f, 1.0f);
}

TEST_F(AirplaneTest, DropPackageAddsPacket) {
    EXPECT_CALL(*mockAudio, play2D(AIRDROP_SOUND, false)).Times(1);
    Airplane airplane = createAirplane();

    airplane.bindOnDrop([]() {});
    airplane.update(1.0f); // no packet dropped yet

    EXPECT_EQ(airplane.getPackets().size(), 0);

    // Simulate drop
    airplane.dropPackage = true;
    airplane.update(1.0f); // should drop

    EXPECT_EQ(airplane.getPackets().size(), 1);
    // EXPECT_TRUE(mockAudio->wasPlayed("packet.wav"));
}

TEST_F(AirplaneTest, CooldownPreventsRapidDrop) {
    Airplane airplane = createAirplane();
    airplane.bindOnDrop([]() {});

    airplane.dropPackage = true;
    airplane.update(1.0f);
    EXPECT_EQ(airplane.getPackets().size(), 1);

    airplane.dropPackage = true;
    airplane.update(0.1f);
    EXPECT_EQ(airplane.getPackets().size(), 0);
}

// holds the controls for a while
static void fly(Airplane& airplane, float seconds, float pitch = 0.0f, float roll = 0.0f,
                float throttle = 0.0f, float fps = 60.0f) {
    for (int i = 0; i < (int)(seconds * fps + 0.5f); ++i) {
        airplane.steer(pitch, roll, 0.0f, throttle);
        airplane.update(1.0f / fps);
    }
}

TEST_F(AirplaneTest, RealisticCruisesLevelWithoutInput) {
    Airplane airplane = createAirplane();
    fly(airplane, 10.0f);
    EXPECT_NEAR(airplane.getPos().x, 0.0f, 0.1f);
    EXPECT_NEAR(airplane.getPos().y, 0.0f, 1.0f);
    EXPECT_NEAR(glm::length(airplane.getLinearVel()), REngine::CRUISE_SPEED, 1.0f);
}

TEST_F(AirplaneTest, RealisticHoldsTheBankAndTurns) {
    Airplane airplane = createAirplane();
    fly(airplane, 0.6f, 0.0f, 1.0f);
    fly(airplane, 1.0f);
    float bank = airplane.getBank();
    EXPECT_GT(bank, glm::radians(REngine::AILERON_RATE * 0.6f * 0.8f)); // most of 0.6 s at full rate
    EXPECT_LT(airplane.getDirection().x, -0.1f); // left
    fly(airplane, 3.0f);
    EXPECT_NEAR(airplane.getBank(), bank, glm::radians(3.0f));
}

TEST_F(AirplaneTest, RealisticDoesNotWobbleAfterInput) {
    Airplane airplane = createAirplane();
    fly(airplane, 0.6f, 0.5f, 1.0f);
    fly(airplane, 1.0f);
    float lastBank = airplane.getBank(), lastClimb = airplane.getClimb(), travelled = 0.0f;
    float bank = lastBank, climb = lastClimb;
    for (int i = 0; i < 180; ++i) {
        fly(airplane, 1.0f / 60.0f);
        travelled += std::fabs(airplane.getBank() - lastBank) + std::fabs(airplane.getClimb() - lastClimb);
        lastBank = airplane.getBank();
        lastClimb = airplane.getClimb();
    }
    // moving back and forth covers a longer way than the difference between start and end
    float direct = std::fabs(lastBank - bank) + std::fabs(lastClimb - climb);
    EXPECT_LT(travelled, direct + glm::radians(1.0f));
}

TEST_F(AirplaneTest, RealisticClimbingCostsSpeed) {
    Airplane climbing = createAirplane(), diving = createAirplane();
    fly(climbing, 0.8f, 1.0f);
    fly(climbing, 3.0f);
    fly(diving, 0.8f, -1.0f);
    fly(diving, 3.0f);
    EXPECT_LT(glm::length(climbing.getLinearVel()), REngine::CRUISE_SPEED - 4.0f);
    EXPECT_GT(glm::length(diving.getLinearVel()), REngine::CRUISE_SPEED + 4.0f);
}

TEST_F(AirplaneTest, RealisticStallsAndRecovers) {
    Airplane airplane = createAirplane();
    bool stalled = false;
    for (int i = 0; i < 480; ++i) {
        fly(airplane, 1.0f / 60.0f, 1.0f, 0.0f, -1.0f);
        stalled |= airplane.flight.isStalling();
        ASSERT_LT(std::fabs(airplane.getClimb()), glm::radians(REngine::MAX_CLIMB_ANGLE + 1.0f));
    }
    EXPECT_TRUE(stalled);
    fly(airplane, 5.0f, 0.0f, 0.0f, 1.0f);
    EXPECT_FALSE(airplane.flight.isStalling());
    EXPECT_GT(glm::length(airplane.getLinearVel()), 20.0f);
}

TEST_F(AirplaneTest, RealisticFliesTheSameAtAnyFrameRate) {
    Airplane slow = createAirplane(), fast = createAirplane();
    for (Airplane* airplane : {&slow, &fast}) {
        float fps = airplane == &slow ? 20.0f : 200.0f;
        fly(*airplane, 0.6f, 0.3f, 1.0f, 0.0f, fps);
        fly(*airplane, 3.0f, 0.0f, 0.0f, 0.0f, fps);
    }
    EXPECT_GT(glm::dot(slow.getDirection(), fast.getDirection()), std::cos(glm::radians(5.0f)));
    EXPECT_LT(glm::length(slow.getPos() - fast.getPos()), 6.0f);
}

// The model looks towards -X with +Y up and +Z on its left
TEST_F(AirplaneTest, ControlSurfacesFollowTheInput) {
    Airplane airplane = createAirplane();
    auto moved = [&airplane](const char* part, glm::vec3 point) {
        return glm::vec3(airplane.getPartTransform(part) * glm::vec4(point, 1.0f)) - point;
    };
    const glm::vec3 elevator(3.06f, -0.11f, 0.0f), rudder(3.0f, 1.0f, 0.0f),
                    left(-0.3f, 0.3f, 2.5f), right(-0.3f, 0.3f, -2.5f); // rear edges

    for (int i = 0; i < 60; ++i) {
        airplane.steer(1.0f, 1.0f, 1.0f, 0.0f); // nose up, roll left, yaw left
        airplane.update(1.0f / 60.0f);
    }
    EXPECT_GT(moved("profondeur", elevator).y, 0.05f);
    EXPECT_GT(moved("direction", rudder).z, 0.05f);
    EXPECT_GT(moved("flaperonG", left).y, 0.05f);
    EXPECT_LT(moved("flaperonD", right).y, -0.05f);

    fly(airplane, 2.0f);
    EXPECT_NEAR(glm::length(moved("profondeur", elevator)), 0.0f, 0.001f);
    EXPECT_NEAR(glm::length(moved("direction", rudder)), 0.0f, 0.001f);
}

TEST_F(AirplaneTest, PropellerTurnsAroundItsSpinner) {
    Airplane airplane = createAirplane();
    fly(airplane, 0.5f);
    glm::mat4 before = airplane.getPartTransform("helice");
    fly(airplane, 1.0f / 60.0f);
    glm::mat4 after = airplane.getPartTransform("helice");

    const glm::vec4 hub(-2.95f, -0.102f, 0.0f, 1.0f), blade(-2.95f, 0.72f, 0.0f, 1.0f);
    EXPECT_NEAR(glm::length(after * hub - hub), 0.0f, 0.01f);
    EXPECT_GT(glm::length(after * blade - before * blade), 0.1f);
    EXPECT_EQ(after, airplane.getPartTransform("bol"));
}

// angle by which the camera is not behind the plane, in degrees
static float cameraOffset(Airplane& airplane, Camera& camera) {
    glm::vec3 nose = airplane.getDirection();
    return glm::degrees(std::acos(glm::clamp(glm::dot(
        glm::normalize(glm::vec2(nose.x, nose.z)),
        glm::normalize(glm::vec2(camera.direction.x, camera.direction.z))), -1.0f, 1.0f)));
}

TEST_F(AirplaneTest, CameraSwingsBehindThePlane) {
    Airplane airplane = createAirplane();
    Camera camera;
    airplane.mount(&camera);
    fly(airplane, 0.1f);
    EXPECT_NEAR(cameraOffset(airplane, camera), 0.0f, 0.1f);

    fly(airplane, 0.8f, 0.0f, 1.0f);
    fly(airplane, 2.0f);
    EXPECT_GT(cameraOffset(airplane, camera), 4.0f); // the turn is visible
    EXPECT_LT(cameraOffset(airplane, camera), 25.0f);

    fly(airplane, 0.8f, 0.0f, -1.0f); // level again
    fly(airplane, 4.0f);
    EXPECT_LT(cameraOffset(airplane, camera), 1.0f);
}

TEST_F(AirplaneTest, CameraKeepsThePlaneInPlace) {
    Airplane airplane = createAirplane();
    Camera camera;
    airplane.mount(&camera);
    for (int i = 0; i < 400; ++i) {
        // irregular frame times, turning and looking around
        airplane.steer(0.2f, i < 60 ? 1.0f : 0.0f, 0.0f, 0.0f);
        if (i > 200) airplane.lookAround(1.0f, 0.3f);
        airplane.update(i % 7 == 0 ? 0.05f : 0.012f);
        glm::vec3 seen = camera.getView() * glm::vec4(airplane.getPos() + glm::vec3(0.0f, REngine::CAMERA_HEIGHT, 0.0f), 1.0f);
        ASSERT_NEAR(seen.x, 0.0f, 0.01f);
        ASSERT_NEAR(seen.y, 0.0f, 0.01f);
        ASSERT_LT(seen.z, -5.0f);
    }
}

TEST_F(AirplaneTest, CameraReturnsAfterLookingAround) {
    Airplane airplane = createAirplane();
    Camera camera;
    airplane.mount(&camera);
    fly(airplane, 0.1f);
    airplane.lookAround(120.0f, 500.0f);
    fly(airplane, 0.5f);
    EXPECT_NEAR(cameraOffset(airplane, camera), 120.0f, 1.0f);
    EXPECT_LE(camera.pitch, 45.0f);
    fly(airplane, 6.0f);
    EXPECT_LT(cameraOffset(airplane, camera), 1.0f);
}

TEST_F(AirplaneTest, LightsAreOnTheRightSidesAndOnlyOnAtNight) {
    Airplane airplane = createAirplane(); // looks towards -Z, so its left is -X
    Lighting day = Lighting::at(glm::half_pi<float>()), night = Lighting::at(-glm::half_pi<float>());
    airplane.addLights(day);
    airplane.addLights(night);
    EXPECT_EQ(day.beamStrength, 0.0f);
    EXPECT_EQ(day.lampColor[0], glm::vec3(0.0f));

    EXPECT_LT(night.lampPos[0].x, -4.8f);
    EXPECT_GT(night.lampColor[0].r, night.lampColor[0].g);
    EXPECT_GT(night.lampPos[1].x, 4.8f);
    EXPECT_GT(night.lampColor[1].g, night.lampColor[1].r);

    EXPECT_GT(night.beamStrength, 0.0f);
    EXPECT_LT(night.beamPos.z, -2.8f); // in front of the propeller
    EXPECT_LT(night.beamDir.z, -0.9f);
    EXPECT_LT(night.beamDir.y, 0.0f);

    airplane.landingLight = false;
    airplane.addLights(night);
    EXPECT_EQ(night.beamStrength, 0.0f);
}

namespace {
    const float SEA = 5.0f;
    void addWater(Airplane& airplane, std::function<float(glm::vec2)> depth = [](glm::vec2){ return 30.0f; }){
        airplane.floats.water.height = SEA;
        airplane.floats.water.depth = depth;
    }
    void sail(Airplane& airplane, float seconds, float pitch, float roll, float throttle, float fps = 60.0f){
        for (int i = 0; i < (int)(seconds * fps); ++i){
            airplane.floats.water.time += 1.0f / fps;
            airplane.steer(pitch, roll, 0.0f, throttle);
            airplane.update(1.0f / fps);
        }
    }
    // comes down on the water and stops there
    void land(Airplane& airplane){
        airplane.setPos({0.0f, SEA + 6.0f, 0.0f});
        for (int i = 0; i < 40 * 60 && !(airplane.isFloating() && glm::length(airplane.getLinearVel()) < 1.0f); ++i)
            sail(airplane, 1.0f / 60.0f, 0.0f, 0.0f, -1.0f);
    }
}

TEST_F(AirplaneTest, LandsOnTheWaterAndFloats) {
    for (bool realistic : {true, false}) {
        Airplane airplane = createAirplane();
        airplane.flight.realistic = realistic;
        addWater(airplane);
        if (!realistic) airplane.setPos({0.0f, SEA + 1.0f, 0.0f});
        else land(airplane);
        sail(airplane, 25.0f, 0.0f, 0.0f, 0.0f);
        ASSERT_TRUE(airplane.isFloating()) << "realistic " << realistic;
        for (int i = 0; i < 600; ++i) {
            sail(airplane, 1.0f / 60.0f, 0.0f, 0.0f, 0.0f);
            ASSERT_NEAR(airplane.getPos().y, SEA + Floats::KEEL - Floats::DRAFT, 0.35f);
            ASSERT_LT(std::fabs(airplane.getBank()), 0.12f);
            ASSERT_LT(std::fabs(airplane.getClimb()), 0.16f);
        }
        EXPECT_LT(glm::length(airplane.getLinearVel()), 1.0f);
    }
}

TEST_F(AirplaneTest, TakesOffFromTheWater) {
    for (float pull : {0.0f, 1.0f}) { // it also works without the arrow keys
        Airplane airplane = createAirplane();
        addWater(airplane);
        land(airplane);
        const glm::vec3 start = airplane.getPos();
        float seconds = 0.0f;
        while (seconds < 40.0f && airplane.getPos().y < SEA + 4.0f) {
            sail(airplane, 0.1f, glm::length(airplane.getLinearVel()) > 18.0f ? pull : 0.0f, 0.0f, 1.0f);
            seconds += 0.1f;
        }
        RecordProperty(pull > 0.0f ? "pulled" : "alone", (int)(seconds * 10.0f));
        EXPECT_GT(airplane.getPos().y, SEA + 3.9f) << "pull " << pull;
        EXPECT_LT(seconds, pull > 0.0f ? 14.0f : 22.0f);
        EXPECT_GT(seconds, 3.0f);
        EXPECT_LT(glm::distance(start, airplane.getPos()), 380.0f);
        sail(airplane, 3.0f, 0.0f, 0.0f, 0.0f);
        EXPECT_FALSE(airplane.isFloating());
    }
}

TEST_F(AirplaneTest, OriginalFlightAlsoLeavesTheWater) {
    Airplane airplane = createAirplane();
    airplane.flight.realistic = false;
    addWater(airplane);
    airplane.setPos({0.0f, SEA + 1.0f, 0.0f});
    sail(airplane, 5.0f, 0.0f, 0.0f, 0.0f);
    ASSERT_TRUE(airplane.isFloating());
    sail(airplane, 6.0f, 0.0f, 0.0f, 1.0f);
    sail(airplane, 6.0f, 1.0f, 0.0f, 1.0f);
    EXPECT_GT(airplane.getPos().y, SEA + 5.0f);
}

TEST_F(AirplaneTest, SteersOnTheWater) {
    Airplane airplane = createAirplane();
    addWater(airplane);
    land(airplane);
    sail(airplane, 0.4f, 0.0f, 0.0f, 1.0f); // a bit of throttle
    sail(airplane, 3.0f, 0.0f, 0.0f, 0.0f);
    EXPECT_GT(glm::length(airplane.getLinearVel()), 1.0f);
    sail(airplane, 2.0f, 0.0f, 1.0f, 0.0f); // A
    EXPECT_LT(airplane.getDirection().x, -0.3f);
    EXPECT_LT(std::fabs(airplane.getBank()), 0.15f);
    EXPECT_TRUE(airplane.isFloating());
    // and goes where it looks to
    sail(airplane, 2.0f, 0.0f, 0.0f, 0.0f);
    EXPECT_GT(glm::dot(glm::normalize(airplane.getLinearVel()), airplane.getDirection()), 0.95f);
}

TEST_F(AirplaneTest, HardLandingStaysOnTheSurface) {
    Airplane airplane = createAirplane();
    addWater(airplane);
    airplane.setPos({0.0f, SEA + 60.0f, 0.0f});
    int landings = 0;
    for (int i = 0; i < 20 * 60; ++i) {
        sail(airplane, 1.0f / 60.0f, i < 300 ? -1.0f : 0.0f, 0.0f, -1.0f);
        ASSERT_GT(airplane.getPos().y, SEA + Floats::KEEL - 1.0f) << i;
        ASSERT_TRUE(std::isfinite(airplane.getPos().y));
        Floats::Splash s;
        while (airplane.floats.splashed(s)) landings += s.landing;
    }
    EXPECT_GE(landings, 1);
    EXPECT_LE(landings, 8); // it doesn't hop around for long
    EXPECT_TRUE(airplane.isFloating());
}

TEST_F(AirplaneTest, FloatsThrowTheWaterOutToBothSides) {
    Airplane airplane = createAirplane();
    addWater(airplane);
    land(airplane);
    sail(airplane, 60.0f, 0.0f, 0.0f, 0.0f); // until it stands
    Floats::Splash s;
    while (airplane.floats.splashed(s)) {}

    // how much water, and how much more of it on the right than on the left
    auto spray = [&](float seconds, float engine) {
        glm::vec2 sum(0.0f);
        for (int i = 0; i < seconds * 60.0f; ++i) {
            sail(airplane, 1.0f / 60.0f, 0.0f, 0.0f, engine);
            const glm::vec3 nose = airplane.getDirection(), right = glm::normalize(glm::cross(nose, glm::vec3(0.0f, 1.0f, 0.0f)));
            while (airplane.floats.splashed(s)) {
                if (s.landing) continue;
                EXPECT_NEAR(glm::length(s.out), 1.0f, 0.01f);
                EXPECT_LT(glm::distance(s.position, airplane.getPos()), 4.0f);
                sum += glm::vec2(s.strength, s.strength * glm::dot(s.out, right)) * s.seconds;
            }
        }
        return sum;
    };
    EXPECT_NEAR(spray(2.0f, 0.0f).x, 0.0f, 1e-3f) << "it stands still";
    const glm::vec2 slow = spray(1.5f, 1.0f), fast = spray(1.5f, 1.0f);
    EXPECT_GT(fast.x, slow.x * 1.5f);
    EXPECT_NEAR(fast.y, 0.0f, fast.x * 0.05f);
}

TEST_F(AirplaneTest, StopsAtTheBeachAndAtPiers) {
    Airplane airplane = createAirplane(); // towards -z
    addWater(airplane, [](glm::vec2 p){ return (p.y + 300.0f) * 0.2f; });
    land(airplane);
    const float x = airplane.getPos().x;
    sail(airplane, 1.0f, 0.0f, 0.0f, 1.0f);
    sail(airplane, 60.0f, 0.0f, 0.0f, 0.0f);
    if (airplane.isFloating()) EXPECT_GT(airplane.getPos().z, -300.0f);

    Airplane other = createAirplane();
    addWater(other);
    land(other);
    const float z = other.getPos().z;
    other.floats.water.obstacles = {{{-20.0f, z - 12.0f}, {20.0f, z - 12.0f}, 1.0f}};
    sail(other, 0.5f, 0.0f, 0.0f, 1.0f);
    sail(other, 15.0f, 0.0f, 0.0f, 0.0f);
    EXPECT_GT(other.getPos().z, z - 12.0f + 2.0f);
    EXPECT_LT(other.getPos().z, z - 5.0f);
    (void)x;
}

TEST_F(AirplaneTest, HandsPackagesOverOnTheWater) {
    Airplane airplane = createAirplane();
    addWater(airplane);
    land(airplane);
    int dropped = 0;
    airplane.bindOnDrop([&]{ ++dropped; });
    airplane.dropPackage = true;
    airplane.update(1.0f / 60.0f);
    EXPECT_EQ(dropped, 1);
    EXPECT_TRUE(airplane.getPackets().empty());
}

// --- land
namespace {
    const float LAND = 10.0f;
    float keelAbove(const Airplane& a, const std::function<float(glm::vec2)>& ground) {
        return a.getPos().y - ground({a.getPos().x, a.getPos().z});
    }
}

TEST_F(AirplaneTest, NeverGetsBelowTheGround) {
    // a meadow, a mountain, a cliff and hills, and the plane dives into each of them
    const std::function<float(glm::vec2)> lands[] = {
        [](glm::vec2) { return LAND; },
        [](glm::vec2 p) { return LAND + std::max(-p.y - 60.0f, 0.0f) * 0.7f; },
        [](glm::vec2 p) { return LAND + 90.0f * glm::smoothstep(60.0f, 85.0f, -p.y); },
        [](glm::vec2 p) { return LAND + 14.0f * std::sin(p.x * 0.05f) * std::sin(p.y * 0.06f); }};
    for (bool realistic : {true, false}) for (float fps : {20.0f, 60.0f}) for (const auto& land : lands) for (float push : {-1.0f, 0.0f}) {
        Airplane airplane = createAirplane();
        airplane.flight.realistic = realistic;
        airplane.floats.water.height = 0.0f;
        airplane.floats.water.depth = [land](glm::vec2 p) { return -land(p); };
        airplane.setPos({3.0f, LAND + 26.0f, 30.0f});
        float fastest = 0.0f;
        for (int i = 0; i < (int)(25.0f * fps); ++i) {
            airplane.steer(push, 0.0f, 0.0f, 1.0f);
            airplane.update(1.0f / fps);
            ASSERT_TRUE(std::isfinite(glm::length(airplane.getPos())));
            ASSERT_GT(keelAbove(airplane, land), 0.85f) << "realistic " << realistic << " at " << i / fps;
            fastest = std::max(fastest, glm::length(airplane.getLinearVel()));
        }
        EXPECT_LT(fastest, 90.0f);
    }
}

TEST_F(AirplaneTest, LandsOnAMeadowAndTakesOffAgain) {
    Airplane airplane = createAirplane();
    airplane.floats.water.height = 0.0f;
    airplane.floats.water.depth = [](glm::vec2) { return -LAND; };
    airplane.setPos({0.0f, LAND + 8.0f, 0.0f});
    for (int i = 0; i < 60 * 30; ++i) { airplane.steer(0.0f, 0.0f, 0.0f, -1.0f); airplane.update(1.0f / 60.0f); }
    EXPECT_LT(glm::length(airplane.getLinearVel()), 0.3f);
    EXPECT_NEAR(airplane.getPos().y, LAND + Floats::KEEL, 0.1f);
    EXPECT_NEAR(airplane.getBank(), 0.0f, 0.03f);
    EXPECT_NEAR(airplane.getClimb(), 0.0f, 0.05f);
    EXPECT_FALSE(airplane.isFloating());
    for (int i = 0; i < 60 * 25; ++i) { airplane.steer(i > 600 ? 0.5f : 0.0f, 0.0f, 0.0f, 1.0f); airplane.update(1.0f / 60.0f); }
    EXPECT_GT(airplane.getPos().y, LAND + 15.0f);
}

TEST_F(AirplaneTest, DoesNotGetStuckOnAMountain) {
    Airplane airplane = createAirplane();
    airplane.floats.water.height = 0.0f;
    const auto slope = [](glm::vec2 p) { return LAND + std::max(-p.y, 0.0f) * 0.6f; };
    airplane.floats.water.depth = [slope](glm::vec2 p) { return -slope(p); };
    // it stands there with its nose to the top
    airplane.setPos({0.0f, slope({0.0f, -150.0f}) + 2.0f, -150.0f});
    airplane.setLinearVel(glm::vec3(0.0f));
    airplane.floats.water.obstacles.clear();
    float farthest = -1e9f;
    for (int i = 0; i < 60 * 30; ++i) {
        airplane.steer(0.0f, 0.0f, 0.0f, 1.0f);
        airplane.update(1.0f / 60.0f);
        farthest = std::max(farthest, glm::length(airplane.getLinearVel()));
    }
    EXPECT_GT(farthest, 20.0f); // fast enough to fly
}

TEST_F(AirplaneTest, CanStandPerfectlyStill) {
    for (bool realistic : {true, false}) {
        Airplane airplane = createAirplane(); // has no speed yet
        airplane.flight.realistic = realistic;
        addWater(airplane);
        airplane.floats.water.waves = 0.0f;
        airplane.setPos({0.0f, SEA + Floats::KEEL - Floats::DRAFT, 0.0f});
        airplane.crewed = false;
        for (int i = 0; i < 60; ++i) sail(airplane, 5.0f, 0.0f, 0.0f, 0.0f);
        ASSERT_TRUE(std::isfinite(glm::length(airplane.getPos()))) << "realistic " << realistic;
        ASSERT_TRUE(std::isfinite(airplane.getClimb()) && std::isfinite(airplane.getBank()));
        EXPECT_TRUE(airplane.isFloating());
        // and starts again from there
        airplane.crewed = true;
        sail(airplane, 4.0f, 0.0f, 0.0f, 1.0f);
        EXPECT_GT(glm::length(airplane.getLinearVel()), 5.0f);
    }
}

TEST_F(AirplaneTest, WaterRushesAsLongAsItGlides) {
    for (float fps : {30.0f, 120.0f}) {
        Airplane airplane = createAirplane();
        addWater(airplane);
        EXPECT_EQ(airplane.floats.getRushing(), 0.0f);
        land(airplane);
        sail(airplane, 3.0f, 0.0f, 0.0f, -1.0f, fps);
        const float still = airplane.floats.getRushing();
        EXPECT_LT(still, 0.1f);
        // full throttle, the water keeps it down
        float quietest = 1.0f, loudest = 0.0f;
        for (int i = 0; i < (int)(12.0f * fps); ++i) {
            sail(airplane, 1.01f / fps, 0.0f, 0.0f, 1.0f, fps);
            const float v = glm::length(airplane.getLinearVel());
            ASSERT_GE(airplane.floats.getRushing(), 0.0f);
            ASSERT_LE(airplane.floats.getRushing(), 1.0f);
            if (v < 13.0f || airplane.floats.sinceTouch() > 0.1f) continue; // it fades as soon as it takes off
            if (loudest > 0.0f || airplane.floats.getRushing() > 0.4f) quietest = std::min(quietest, airplane.floats.getRushing());
            loudest = std::max(loudest, airplane.floats.getRushing());
        }
        EXPECT_GT(loudest, 0.6f) << fps;
        EXPECT_GT(quietest, 0.2f) << fps; // no gaps between the waves
        // nothing left in the air
        airplane.setPos({0.0f, SEA + 40.0f, 0.0f});
        sail(airplane, 1.5f, 0.0f, 0.0f, 1.0f, fps);
        EXPECT_LT(airplane.floats.getRushing(), 0.01f);
    }
}

TEST_F(AirplaneTest, WaitsOnTheWaterWithoutCrew) {
    Airplane airplane = createAirplane();
    addWater(airplane);
    land(airplane);
    sail(airplane, 1.0f, 0.0f, 0.0f, 1.0f);
    airplane.crewed = false;
    sail(airplane, 30.0f, 0.0f, 0.0f, 0.0f);
    EXPECT_LT(airplane.flight.getEngine(), 0.01f);
    const glm::vec3 p = airplane.getPos();
    sail(airplane, 20.0f, 0.0f, 0.0f, 0.0f);
    EXPECT_LT(glm::distance(p, airplane.getPos()), 1.0f);
    EXPECT_TRUE(airplane.isFloating());
}
