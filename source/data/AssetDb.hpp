#pragma once

#include "assetsDb_generated.h"
#include "types/types.hpp"

#include <cstdint>
#include <entt/entt.hpp>
#include <string>
#include <vector>

namespace p3d::db
{

struct AssetsDbContext
{
    std::vector<std::uint8_t> buffer;
    const P3D::AssetsDb* db = nullptr;
};

constexpr std::uint32_t makeAssetKey(int type, int id)
{
    return (static_cast<std::uint32_t>(type) << 16u) | static_cast<std::uint32_t>(id & 0xFFFF);
}

/**
 * @brief Loads assets_db.bin from disk and stores it in registry.ctx().
 */
bool loadAssetsDb(entt::registry& registry, const std::string& path);

/**
 * @brief Returns the loaded AssetsDb root pointer (or nullptr if not loaded).
 */
const P3D::AssetsDb* getAssetsDb(const entt::registry& registry);

/**
 * @brief Looks up an EnvironmentConfig by name (O(log N) binary search).
 */
const Types::EnvironmentConfig* getEnvironmentConfig(const entt::registry& registry, const char* name);

} // namespace p3d::db
