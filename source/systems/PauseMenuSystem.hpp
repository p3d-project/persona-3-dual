#pragma once

#include "types/types.hpp"
#include "uiAnimation/UIAnimationHandle.hpp"

#include <entt/entt.hpp>
#include <etl/stack.h>
#include <string>

namespace p3d
{

enum class PauseMenuId
{
    Root = 0,
    Debug,
    View,
    Cutscene,
    Music,
    BattleMusic,
    LocationMusic,
    MenuMusic,
    OtherMusic,
    CharacterAnim,
    Skill,
    SkillsList,
    Item,
    Persona,
    Equip,
    Status,
    SLink,
    System,
};

struct PauseMenuFrame
{
    PauseMenuId id = PauseMenuId::Root;
    int selectedIndex = 0;
    int scrollOffset = 0;
};

struct PauseMenuContext
{
    entt::registry* reg = nullptr;
    bool active = false;
    PauseMenuId currentMenu = PauseMenuId::Root;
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
