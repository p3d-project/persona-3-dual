/**
 * @file    PauseMenuSystem.hpp
 * @brief   Declares the pause menu state, submenu identifiers, and ECS system entrypoint.
 * @author  Nolan Kolb (TrueGiles / themoonwalker8692)
 */

#pragma once

#include "types/Types.hpp"
#include "uiAnimation/UIAnimationHandle.hpp"

#include <entt/entt.hpp>
#include <etl/stack.h>

namespace p3d
{

/**
 * @brief Identifiers for each screen in the hierarchical pause menu.
 */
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

/**
 * @brief Saved navigation snapshot pushed onto the pause menu history stack.
 */
struct PauseMenuFrame
{
    PauseMenuId id = PauseMenuId::ROOT;
    int selectedIndex = 0;
    int scrollOffset = 0;
};

/**
 * @brief ECS context (stored in registry.ctx()) holding active pause menu state and selector animation.
 */
struct PauseMenuContext
{
    entt::registry* reg = nullptr;
    bool active = false;
    PauseMenuId currentMenu = PauseMenuId::ROOT;
    etl::stack<PauseMenuFrame, 5> menuStack;
    const char* cameraOptionLabel = "Camera: Follow";

    ae::q20_12_t jiggleOffsetY{0};
    UIAnimationHandle jiggleHandle;
    bool jiggleWasActive = false;

    /**
     * @brief UIList cursor movement callback that triggers the selector jiggle animation.
     * @param selected Newly highlighted item index.
     */
    void onMove(int selected);

    /**
     * @brief UIList selection callback that dispatches the active submenu action.
     * @param selected Confirmed item index.
     */
    void onSelect(int selected);

    /**
     * @brief UIList cancel callback that pops the submenu stack or closes the pause menu.
     */
    void onCancel();

    /**
     * @brief UIList callback invoked when a pause menu alert finishes displaying.
     */
    void onAlertDismissed();
};

/**
 * @brief Opens the pause menu overlay, hides the overworld HUD, and binds UIList callbacks.
 * @param registry Active EnTT registry.
 */
void openPauseMenu(entt::registry& registry);

/**
 * @brief Closes the pause menu overlay, clears its navigation stack, and restores the overworld HUD.
 * @param registry Active EnTT registry.
 */
void closePauseMenu(entt::registry& registry);

/**
 * @brief Returns true if the pause menu overlay is currently active.
 * @param registry Active EnTT registry.
 * @return True if the pause menu is open.
 */
bool isPauseMenuActive(const entt::registry& registry);

/**
 * @brief Aegis 2 ECS pause menu system driving the data-driven pause_menu UI screen.
 * @param registry Active EnTT registry.
 */
void pauseMenuSystem(entt::registry& registry);

} // namespace p3d
