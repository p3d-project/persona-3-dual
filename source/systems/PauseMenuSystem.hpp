#pragma once

#include <entt/entt.hpp>
#include <string>

namespace p3d
{

struct PauseMenuContext
{
    bool active = false;
    std::string infoMessage = "Pause Menu";
};

void openPauseMenu(entt::registry& registry);
void closePauseMenu(entt::registry& registry);
bool isPauseMenuActive(const entt::registry& registry);

/**
 * @brief Aegis 2 ECS pause menu system driving the data-driven pause_menu UI screen.
 */
void pauseMenuSystem(entt::registry& registry);

} // namespace p3d
