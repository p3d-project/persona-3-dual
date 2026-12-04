#pragma once

#include "components/GraphicsComponent.hpp"
#include "components/MovementComponent.hpp"
#include "components/MusicComponent.hpp"
#include "components/SFXComponent.hpp"
#include "components/TextComponent.hpp"
#include "controllers/AnimationController.hpp"
#include "controllers/VideoController.hpp"
#include "core/timer.hpp"
#include "environment/Environment.hpp"
#include "mapTypes_generated.h"
#include "p3dScene_generated.h"
#include "types/GraphicsTypes.hpp"

#include <array>
#include <cstdint>
#include <entt/entt.hpp>
#include <string>
#include <vector>

namespace p3d
{

enum class SceneTransitionPhase
{
    FADING_IN,
    IDLE,
    FADING_OUT,
};

struct IntroChoreographyState
{
    int bg[4] = {-1, -1, -1, -1};
    int bgSubLogo = -1;
    int bgSubSky = -1;
    int bgSubText = -1;
    bool skyFadeIn = false;

    Sprite logoSprite[2] = {};
    int silhouetteX = -256;
    int silhouetteY = 192;

    bool animateText = false;
    int duration = 4;
    int durationCounter = 0;
    int textAlpha = 0;
    int textAlphaDirection = 1;

    bool displayLogo = false;
    int logoOpacity = 0;

    bool displayOverlay = false;
    int overlayOpacity = 0;
    u16 waveAngle = 0;
    u16 currentRotation = 0;
    int baseSpeed = 20;
    int fluctuation = 50;

    std::string pendingNextScene;
};

struct MainMenuChoreographyState
{
    int bg[3] = {-1, -1, -1};
    bool doorFadeIn = false;
    int silhouetteX = -256;
    int silhouetteY = 192;
    bool isSilhouetteStillMoving = true;
    int brightness = 0;

    bool displayFog = false;
    int fogOpacity = 0;
    u16 waveAngle = 0;
    u16 currentRotation = 0;
    int baseSpeed = 20;
    int fluctuation = 50;

    int submenuDepth = 0; // 0 = root (Load Game / Settings / Return to Title), 1 = level select
    std::string pendingNextScene;
};

struct SceneContext
{
    std::vector<std::uint8_t> sceneBuffer;
    const P3D::Scene::P3DSceneDef* activeScene = nullptr;
    std::string pendingScenePath;
    bool is3DSceneActive = false;

    entt::entity sceneEntity = entt::null;
    entt::entity textSubEntity = entt::null;
    entt::entity textSubAltEntity = entt::null;

    Environment env;
    const Types::EnvironmentConfig* envConfig = nullptr;
    std::vector<std::uint8_t> mapBuffer;
    const Types::CollisionMap* collisionMap = nullptr;
    std::vector<StairSegment> stairsStorage;
    std::vector<HeightRegion> landingsStorage;

    std::string hudTitle;
    std::string promptText;
    bool promptShown = false;

    SceneTransitionPhase transitionPhase = SceneTransitionPhase::FADING_IN;
    Timer fadeTimer;
    IntroChoreographyState intro{};
    MainMenuChoreographyState mainMenu{};
    std::string signContractNextScene;

    uint16_t* textVideoBufferSub = nullptr;
    std::string fontName = "cosmetica";
    std::string fontNameAlt = "noto-sans-jp-black";
};

/**
 * @brief Queues a transition to a data-driven FlatBuffers scene (relative to fatBasePath, e.g. "scenes/disclaimer.bin").
 */
void requestSceneTransition(entt::registry& registry, const std::string& sceneRelPath);

/**
 * @brief Loads the specified P3DSceneDef binary immediately, replacing the current scene.
 */
bool loadP3DScene(entt::registry& registry, const std::string& sceneRelPath);

/**
 * @brief Unloads the active scene, resetting hardware layers, UI screens, and 3D resources.
 */
void unloadP3DScene(entt::registry& registry);

/**
 * @brief Aegis 2 ECS scene system: handles transitions, fades, splash/video/choreography, and overworld triggers + 3D render.
 */
void sceneSystem(entt::registry& registry);

} // namespace p3d
