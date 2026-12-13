/**
 * @file    GameFlowSystem.hpp
 * @brief   Declares Persona 3 Dual game flow initialization and per-frame event dispatch.
 * @author  Taha Rashid (TheBossT910 / thebosst)
 */

#pragma once

#include <entt/entt.hpp>

namespace p3d
{

/**
 * @brief Registers Persona 3 Dual modal predicates with Aegis Engine's scene runtime.
 * @param registry Active EnTT registry.
 */
void initGameFlow(entt::registry& registry);

/**
 * @brief Thin Persona 3 Dual domain event dispatcher: consumes SceneEvents emitted
 *        by Aegis Engine's data-driven sceneSystem (dialogue, battle, pause, main menu,
 *        and contract save) with zero NDS hardware/register code.
 * @param registry Active EnTT registry.
 */
void gameFlowSystem(entt::registry& registry);

} // namespace p3d
