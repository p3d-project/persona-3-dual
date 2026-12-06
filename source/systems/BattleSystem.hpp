#pragma once

#include "systems/BattleCalcs.hpp"

#include <entt/entt.hpp>
#include <string>
#include <vector>

namespace p3d
{

enum class BattlePhase
{
    Inactive = 0,
    ChooseAction,
    ChooseSkill,
    ChoosePersona,
    ChooseTarget,
    ConfirmAllOutAttack,
    ShowAlert,
    EnemyTurn,
};

struct BattleContext
{
    entt::registry* reg = nullptr;
    bool active = false;
    BattlePhase phase = BattlePhase::Inactive;
    BattlePhase alertReturnPhase = BattlePhase::ChooseAction;

    std::vector<entt::entity> turnOrder;
    std::size_t currentTurnIndex = 0;

    int pendingAction = -1; // 0 = Attack, 1 = Persona Skill
    const P3D::Battle::SkillDef* pendingSkill = nullptr;
    bool targetHeal = false;
    bool advanceAfterAlert = false;
    bool endBattleAfterAlert = false;

    std::string headerText;
    std::string alertMessage;
    std::vector<std::string> optionLabels;
    std::vector<entt::entity> targetEntities;
    std::vector<const P3D::Battle::SkillDef*> skillOptions;
    std::vector<std::uint8_t> personaIndices;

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
 * @brief Ends the active battle, destroys BattleActor entities, restores overworld HUD & BGM.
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
