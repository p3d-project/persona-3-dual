#pragma once

#include "battleDb_generated.h"

#include <cstdint>
#include <deque>
#include <entt/entt.hpp>
#include <string>
#include <unordered_map>
#include <vector>

#ifdef __NDS__
#include "battleActions/enemies/EnemyProfile.hpp"
#include "battleActions/party/CharacterProfile.hpp"
#include "battleActions/personas/PersonaBase.hpp"
#include "battleActions/skills/Skill.hpp"
#endif

namespace p3d::db
{

struct BattleDbContext
{
    std::vector<std::uint8_t> buffer;
    const P3D::Battle::BattleDb* db = nullptr;

#ifdef __NDS__
    std::unordered_map<std::string, Skill> skills;
    std::unordered_map<std::string, PersonaBase> personas;
    std::deque<std::vector<Skill*>> skillPointerArrays;
    std::unordered_map<std::string, EnemyProfile> enemyProfiles;
    std::unordered_map<std::string, CharacterProfile> characterProfiles;
#endif
};

/**
 * @brief Loads battle_db.bin from disk into registry.ctx() and materializes
 *        runtime lookup caches on NDS.
 */
bool loadBattleDb(entt::registry& registry, const std::string& path);

/**
 * @brief Returns the loaded immutable FlatBuffers BattleDb root pointer.
 */
const P3D::Battle::BattleDb* getBattleDb(const entt::registry& registry);

#ifdef __NDS__
Skill* getSkill(entt::registry& registry, const char* id);
PersonaBase* getPersona(entt::registry& registry, const char* id);
const EnemyProfile* getEnemyProfile(const entt::registry& registry, const char* id);
const CharacterProfile* getCharacterProfile(const entt::registry& registry, const char* id);
#endif

} // namespace p3d::db
