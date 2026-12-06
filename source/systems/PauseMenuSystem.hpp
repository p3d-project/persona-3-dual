/**
 * @file    PauseMenuSystem.hpp
 * @brief   Declares the pause menu state, submenu identifiers, and ECS system entrypoint.
 * @author  Taha Rashid (TheBossT910 / thebosst)
 */

#pragma once

#include "types/types.hpp"
#include "uiAnimation/UIAnimationHandle.hpp"

#include <entt/entt.hpp>
#include <etl/stack.h>
#include <string>

namespace p3d
{

enum class PauseMenuId : uint8_t
{
    ROOT = 0,
    DEBUG,
    VIEW,
    CUTSCENE,
    MUSIC,
    BATTLE_MUSIC,
    LOCATION_MUSIC,
    MENU_MUSIC,
    OTHER_MUSIC,
    CHARACTER_ANIM,
    SKILL,
    SKILLS_LIST,
    ITEM,
    PERSONA,
    EQUIP,
    STATUS,
    S_LINK,
    SYSTEM,
};

struct PauseMenuFrame
{
    PauseMenuId id = PauseMenuId::ROOT;
    int selectedIndex = 0;
    int scrollOffset = 0;
};

struct PauseMenuContext
{
    entt::registry* reg = nullptr;
    bool active = false;
    PauseMenuId currentMenu = PauseMenuId::ROOT;
    etl::stack<PauseMenuFrame, 5> menuStack;
    std::string cameraOptionLabel = "Camera: Follow";

    ae::q20_12_t jiggleOffsetY{0};
    UIAnimationHandle jiggleHandle;
};

void openPauseMenu(entt::registry& registry);
void closePauseMenu(entt::registry& registry);
bool isPauseMenuActive(const entt::registry& registry);

/**
 * @brief Aegis 2 ECS pause menu system driving the data-driven pause_menu UI screen.
 */
void pauseMenuSystem(entt::registry& registry);

} // namespace p3d
