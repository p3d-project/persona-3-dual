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

#include <cstdint>
#include <entt/entt.hpp>
#include <string>
#include <vector>

namespace p3d
{

struct SceneContext
{
    std::vector<std::uint8_t> sceneBuffer;
    const P3D::Scene::P3DSceneDef* activeScene = nullptr;
    std::string pendingScenePath;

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

    int32_t splashFramesRemaining = 0;
    int32_t choreographyFrame = 0;
    Timer fadeTimer;
    bool fadingIn = false;
    bool fadingOut = false;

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
