/**
 * @file    BattleDb.hpp
 * @brief   Declares FlatBuffers BattleDb loading and access helpers.
 * @author  Taha Rashid (TheBossT910 / thebosst)
 */

#pragma once

#include "battleDb_generated.h"

#include <cstdint>
#include <entt/entt.hpp>
#include <string>
#include <vector>

namespace p3d::db
{

/**
 * @brief Owns the immutable FlatBuffers battle_db.bin buffer in registry.ctx().
 *        All skill, persona, equipment, enemy, and character lookups are zero-copy O(log N).
 */
struct BattleDbContext
{
    std::vector<std::uint8_t> buffer;
    const P3D::Battle::BattleDb* db = nullptr;
};

/**
 * @brief Loads battle_db.bin from disk and stores it in registry.ctx().
 * @param registry Active EnTT registry.
 * @param path Full path to battle_db.bin.
 * @return True if the database loaded and verified successfully.
 */
bool loadBattleDb(entt::registry& registry, const std::string& path);

/**
 * @brief Returns the loaded BattleDb root pointer (or nullptr if not loaded).
 * @param registry Active EnTT registry.
 * @return Pointer to the immutable FlatBuffers BattleDb root, or nullptr.
 */
const P3D::Battle::BattleDb* getBattleDb(const entt::registry& registry);

} // namespace p3d::db
