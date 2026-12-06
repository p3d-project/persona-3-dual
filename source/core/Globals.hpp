/**
 * @file    Globals.hpp
 * @brief   Holds global runtime variables and the Aegis Engine 2 ECS registry.
 * @author  Taha Rashid (TheBossT910 / thebosst)
 */

#pragma once

#include <cstdint>
#include <entt/entt.hpp>
#include <string>

#include "systems/CameraSystem.hpp"
#include "types/P3DSaveTypes.hpp"

// Global runtime state
extern volatile int32_t frame;
extern volatile uint32_t systemKeysDown;
extern volatile uint32_t systemKeysHeld;
extern std::string fatBasePath;
inline constexpr GameVersion gameVersion{2, 0, 0};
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

// Aegis Engine 2 ECS registry
extern entt::registry registry;

/**
 * @brief Returns (or lazily emplaces) the CameraSystem singleton stored in the global ECS registry context.
 * @return Reference to the active CameraSystem.
 */
inline CameraSystem& getCameraSystem()
{
    return registry.ctx().contains<CameraSystem>() ? registry.ctx().get<CameraSystem>()
                                                   : registry.ctx().emplace<CameraSystem>();
}
