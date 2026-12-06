/**
 * @file    AssetDb.hpp
 * @brief   Declares FlatBuffers AssetsDb loading and lookup helpers.
 * @author  Taha Rashid (TheBossT910 / thebosst)
 */

#pragma once

#include "assetsDb_generated.h"
#include "types/Types.hpp"

#include <cstdint>
#include <entt/entt.hpp>
#include <string>
#include <vector>

namespace p3d::db
{

/**
 * @brief Owns the immutable FlatBuffers assets_db.bin backing buffer in registry.ctx().
 */
struct AssetsDbContext
{
    std::vector<std::uint8_t> buffer; ///< Raw FlatBuffers binary loaded from FAT.
    const P3D::AssetsDb* db = nullptr;
};

/**
 * @brief Packs a category type and entry ID into a 32-bit lookup key for AssetsDb tables.
 * @param type Asset category enum value (AudioType or SpriteType).
 * @param id Category-local entry ID.
 * @return Packed 32-bit FlatBuffers lookup key.
 */
constexpr std::uint32_t makeAssetKey(int type, int id)
{
    return (static_cast<std::uint32_t>(type) << 16u) | static_cast<std::uint32_t>(id & 0xFFFF);
}

/**
 * @brief Loads assets_db.bin from disk and stores it in registry.ctx().
 * @param registry Active EnTT registry.
 * @param path Full path to assets_db.bin.
 * @return True if the database loaded and verified successfully.
 */
bool loadAssetsDb(entt::registry& registry, const std::string& path);

/**
 * @brief Returns the loaded AssetsDb root pointer (or nullptr if not loaded).
 * @param registry Active EnTT registry.
 * @return Pointer to the immutable FlatBuffers AssetsDb root, or nullptr.
 */
const P3D::AssetsDb* getAssetsDb(const entt::registry& registry);

} // namespace p3d::db
