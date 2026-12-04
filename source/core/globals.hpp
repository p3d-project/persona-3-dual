/**
 * @file globals.hpp
 * @brief Holds global variables used game-wide
 */

#pragma once
#include <entt/entt.hpp>
#include <string>

#include "components/DialogueComponent.hpp"
#include "components/GraphicsComponent.hpp"
#include "components/ModelComponent.hpp"
#include "components/MovementComponent.hpp"
#include "components/MusicComponent.hpp"
#include "components/SFXComponent.hpp"
#include "components/TextComponent.hpp"
#include "components/UIAnimationComponent.hpp"

#include "systems/AudioSystem.hpp"
#include "systems/BattleSystem.hpp"
#include "systems/CameraSystem.hpp"
#include "systems/SaveSystem.hpp"
#include "systems/TextSystem.hpp"
#include "systems/UISystem.hpp"

#include "types/P3DAudioTypes.hpp"
#include "types/P3DSaveTypes.hpp"
#include "types/StateTypes.hpp"

#include "utils/IOUtils.hpp"
#include "utils/MathUtils.hpp"
#include "utils/RenderUtils.hpp"
#include "utils/TextUtils.hpp"

// variables
extern volatile int32_t frame;
extern ViewState nextView;
extern volatile u32 systemKeysDown;
extern volatile u32 systemKeysHeld;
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

inline BattleSystem& getBattleSystem()
{
    return registry.ctx().contains<BattleSystem>() ? registry.ctx().get<BattleSystem>()
                                                   : registry.ctx().emplace<BattleSystem>();
}

inline UISystem& getUISystem()
{
    return registry.ctx().contains<UISystem>() ? registry.ctx().get<UISystem>() : registry.ctx().emplace<UISystem>();
}
