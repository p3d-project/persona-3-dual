/**
 * @file    Globals.hpp
 * @brief   Holds global runtime variables and the Aegis Engine 2 ECS registry.
 * @author  Taha Rashid (TheBossT910 / thebosst)
 */

#pragma once

#include <cstdint>
#include <entt/entt.hpp>

#include "systems/CameraSystem.hpp"
#include "types/P3DSaveTypes.hpp"

// Global runtime state
extern volatile int32_t frame;
inline constexpr GameVersion GAME_VERSION{2, 0, 0};
extern Save saveData;

/**
 * @brief Global runtime debug and rendering toggles shared across P3D systems.
 */
class Globals
{
  public:
    static bool enableBillboards;    ///< Enables or disables overworld billboard rendering.
    static bool enableDebugPrint;    ///< Enables or disables on-screen overworld debug telemetry.
    static bool enableCharacterAnim; ///< Enables or disables automatic character skeletal animation.
};

/**
 * @brief Returns (or lazily emplaces) the CameraSystem singleton stored in the ECS registry context.
 * @param reg Active EnTT registry.
 * @return Reference to the active CameraSystem.
 */
inline CameraSystem& getCameraSystem(entt::registry& reg)
{
    return reg.ctx().contains<CameraSystem>() ? reg.ctx().get<CameraSystem>() : reg.ctx().emplace<CameraSystem>();
}
