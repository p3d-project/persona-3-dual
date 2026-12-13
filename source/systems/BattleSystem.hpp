/**
 * @file    BattleSystem.hpp
 * @brief   Declares the ECS battle system, turn order state, and battle menu phases.
 * @author  Nolan Kolb (TrueGiles / themoonwalker8692)
 */

#pragma once

#include "systems/BattleCalcs.hpp"

#include <cstdint>
#include <entt/entt.hpp>
#include <etl/span.h>
#include <etl/string.h>
#include <etl/vector.h>

namespace p3d
{

inline constexpr std::size_t MAX_BATTLE_PARTICIPANTS = 16;
inline constexpr std::size_t MAX_BATTLE_OPTIONS = 16;

/**
 * @brief Active state-machine phase of the turn-based battle UI.
 */
enum class BattlePhase : uint8_t
{
    INACTIVE = 0,
    CHOOSE_ACTION,
    CHOOSE_SKILL,
    CHOOSE_PERSONA,
    CHOOSE_TARGET,
    CONFIRM_ALL_OUT_ATTACK,
    SHOW_ALERT,
    ENEMY_TURN,
};

/**
 * @brief ECS context (stored in registry.ctx()) holding active battle state without core-loop heap allocations.
 */
struct BattleContext
{
    entt::registry* reg = nullptr;
    entt::entity playerEntity = entt::null;
    bool active = false;
    BattlePhase phase = BattlePhase::INACTIVE;
    BattlePhase alertReturnPhase = BattlePhase::CHOOSE_ACTION;

    etl::vector<entt::entity, MAX_BATTLE_PARTICIPANTS> turnOrder;
    std::size_t currentTurnIndex = 0;

    int8_t pendingAction = -1; ///< 0 = Attack, 1 = Persona Skill.
    const P3D::Battle::SkillDef* pendingSkill = nullptr;
    bool targetHeal = false;
    bool advanceAfterAlert = false;
    bool endBattleAfterAlert = false;
    bool allOutAttackOfferedThisKnockdown = false;
    bool pendingOneMore = false;
    int personaBeforeSwitch = -1;
    bool switchedPersonaThisTurn = false;

    etl::string<48> headerText;
    etl::string<128> alertMessage;
    etl::vector<etl::string<32>, MAX_BATTLE_OPTIONS> optionLabels;
    etl::vector<entt::entity, MAX_BATTLE_PARTICIPANTS> targetEntities;
    etl::vector<const P3D::Battle::SkillDef*, MAX_BATTLE_OPTIONS> skillOptions;
    etl::vector<uint8_t, MAX_BATTLE_OPTIONS> personaIndices;

    BattleResult result{};

    /**
     * @brief UIList selection callback invoked when the player confirms a battle menu item.
     * @param selected Index of the chosen item.
     */
    void onSelect(int selected);

    /**
     * @brief UIList cancel callback invoked when the player presses B in a battle submenu.
     */
    void onCancel();

    /**
     * @brief UIList callback invoked when a battle alert banner finishes displaying.
     */
    void onAlertDismissed();
};

/**
 * @brief Starts a data-driven battle encounter spawning EnTT BattleActor entities backed zero-copy by battle_db.bin.
 * @param registry Active EnTT registry.
 * @param playerId Character profile key for the player leader.
 * @param partyIds Span of party member profile keys.
 * @param enemyIds Span of enemy profile keys.
 * @param condition Encounter start condition (even, player advantage, or enemy advantage).
 * @return True if the battle initialized successfully.
 */
bool startBattle(entt::registry& registry,
                 const char* playerId,
                 etl::span<const char* const> partyIds,
                 etl::span<const char* const> enemyIds,
                 BattleStartCondition condition = BattleStartCondition::EVEN);

/**
 * @brief Ends the active battle, destroys BattleActor entities, and restores the overworld HUD and BGM.
 * @param registry Active EnTT registry.
 */
void endBattle(entt::registry& registry);

/**
 * @brief Returns whether a battle encounter is currently active.
 * @param registry Active EnTT registry.
 * @return True if a battle is active.
 */
bool isBattleActive(const entt::registry& registry);

/**
 * @brief Advances turn-based combat logic, enemy AI turns, and battle_menu UI state.
 * @param registry Active EnTT registry.
 */
void battleSystem(entt::registry& registry);

} // namespace p3d
