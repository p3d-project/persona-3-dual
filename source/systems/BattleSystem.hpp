#pragma once

#include "systems/BattleCalcs.hpp"

#include <entt/entt.hpp>
#include <string>
#include <vector>

namespace p3d
{

struct BattleContext
{
    bool active = false;
    std::vector<entt::entity> turnOrder;
    std::size_t currentTurnIndex = 0;

    std::string statusText;
    BattleResult result{};
};

/**
 * @brief Starts a data-driven battle encounter spawning EnTT BattleActor entities
 *        backed zero-copy by battle_db.bin.
 */
bool startBattle(entt::registry& registry,
                 const char* playerId,
                 const std::vector<const char*>& partyIds,
                 const std::vector<const char*>& enemyIds,
                 BattleStartCondition condition = BattleStartCondition::Even);

/**
 * @brief Ends the active battle, destroys BattleActor entities, and restores the overworld HUD.
 */
void endBattle(entt::registry& registry);

/**
 * @brief Returns true if a battle encounter is active.
 */
bool isBattleActive(const entt::registry& registry);

/**
 * @brief Aegis 2 ECS battle system driving turn order, BattleCalcs resolution, and battle_menu UI.
 */
void battleSystem(entt::registry& registry);

} // namespace p3d
