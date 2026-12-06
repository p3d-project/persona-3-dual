/**
 * @file    globals.hpp
 * @brief   Holds global runtime variables and the Aegis Engine 2 ECS registry.
 * @author  Taha Rashid (TheBossT910 / thebosst)
 */

#pragma once
#include <cstdint>
#include <entt/entt.hpp>
#include <string>

#include "components/GraphicsComponent.hpp"
#include "components/MovementComponent.hpp"
#include "components/TextComponent.hpp"

#include "systems/AudioSystem.hpp"
#include "systems/CameraSystem.hpp"
#include "systems/SaveSystem.hpp"
#include "systems/TextSystem.hpp"

#include "types/P3DAudioTypes.hpp"
#include "types/P3DSaveTypes.hpp"

#include "utils/IOUtils.hpp"
#include "utils/MathUtils.hpp"
#include "utils/RenderUtils.hpp"
#include "utils/TextUtils.hpp"

// variables
extern volatile int32_t frame;
extern volatile uint32_t systemKeysDown;
extern volatile uint32_t systemKeysHeld;
extern std::string fatBasePath;
extern inline constexpr GameVersion gameVersion{2, 0, 0};
extern Save saveData;

class Globals
{
  public:
    static bool enableBillboards;
    static bool enableDebugPrint;
    static bool enableCharacterAnim;
    static bool isPauseMenuActive;
};

// Aegis Engine 2 ECS registry & player entity
extern entt::registry registry;
extern entt::entity player;

inline CameraSystem& getCameraSystem()
{
    return registry.ctx().contains<CameraSystem>() ? registry.ctx().get<CameraSystem>()
                                                   : registry.ctx().emplace<CameraSystem>();
}
