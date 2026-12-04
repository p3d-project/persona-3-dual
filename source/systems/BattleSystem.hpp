#pragma once

#include "battleActions/BattleParticipant.hpp"
#include "battleActions/BattleStartCondition.hpp"
#include "battleActions/actions/AttackAction.hpp"
#include "battleActions/actions/Guard.hpp"
#include "battleActions/actions/PersonaAction.hpp"
#include "battleActions/actions/SwitchPersona.hpp"
#include "battleActions/enemies/Enemy.hpp"
#include "battleActions/party/PartyMember.hpp"
#include "battleActions/party/Player.hpp"
#include "battleActions/skills/BattleCalcs.hpp"

#include <entt/entt.hpp>
#include <memory>
#include <string>
#include <vector>

namespace p3d
{

struct BattleContext
{
    bool active = false;
    std::unique_ptr<Player> playerActor;
    std::vector<std::unique_ptr<PartyMember>> partyActors;
    std::vector<std::unique_ptr<Enemy>> enemyActors;
    std::vector<BattleParticipant*> turnOrder;
    std::size_t currentTurnIndex = 0;

    AttackAction attackAction;
    Guard guardAction;
    PersonaAction personaAction;
    SwitchPersona switchPersonaAction;

    std::string statusText;
    Event::BattleResult result{};
};

/**
 * @brief Starts a data-driven battle encounter using profile IDs from battle_db.bin.
 */
bool startBattle(entt::registry& registry,
                 const char* playerId,
                 const std::vector<const char*>& partyIds,
                 const std::vector<const char*>& enemyIds,
                 BattleStartCondition condition = BattleStartCondition::Even);

/**
 * @brief Ends the active battle and restores the overworld HUD.
 */
void endBattle(entt::registry& registry);

/**
 * @brief Returns true if a battle encounter is active.
 */
bool isBattleActive(const entt::registry& registry);

/**
 * @brief Aegis 2 ECS battle system driving turn order, battleActions resolution, and battle_menu UI.
 */
void battleSystem(entt::registry& registry);

} // namespace p3d
