/**
 * @file    BattleCalcs.hpp
 * @brief   BattleActor ECS component, Reload combat calculations, and action resolvers.
 *
 * Formulas directly preserved from Persona 3 Reload battle math
 * (author: Nolan Kolb / TrueGiles / themoonwalker8692), adapted to read
 * immutable P3D::Battle::*Def FlatBuffers tables zero-copy.
 * @author  Nolan Kolb (TrueGiles / themoonwalker8692)
 */

#pragma once

#include "battleDb_generated.h"
#include "types/Types.hpp"

#include <cstdint>
#include <etl/string.h>

namespace p3d
{

/**
 * @brief Encounter start advantage state that governs initial turn order.
 */
enum class BattleStartCondition : uint8_t
{
    PLAYER_ADVANTAGE,
    ENEMY_ADVANTAGE,
    EVEN
};

/**
 * @brief Outcome summary recorded when a battle encounter ends.
 */
struct BattleResult
{
    bool playerDied = false;
};

/**
 * @brief Result of resolving a single battle action (attack, skill, guard, or switch).
 */
struct TurnResult
{
    bool hit = false;
    std::int32_t hpDelta = 0; ///< Negative for damage, positive for healing.
    bool oneMore = false;
    etl::string<32> actionName;
};

/**
 * @brief EnTT ECS component holding mutable per-battle state and zero-copy
 *        pointers into the immutable FlatBuffers battle_db.bin tables.
 */
struct BattleActor
{
    const char* name = "";
    P3D::Battle::ParticipantType participantType = P3D::Battle::ParticipantType_Party;

    std::int32_t maxHp = 0;
    std::int32_t hp = 0;
    std::int32_t maxSp = 0;
    std::int32_t sp = 0;
    std::uint32_t lv = 1;

    ae::q20_12_t currentTurnOrderAgility{0};
    bool guarding = false;
    bool knockedDown = false;

    // Zero-copy pointers into battle_db.bin
    const P3D::Battle::BattleStatsDef* stats = nullptr;
    const P3D::Battle::WeaponDef* weapon = nullptr;
    const P3D::Battle::ArmourDef* armour = nullptr;
    const P3D::Battle::ShoeDef* shoe = nullptr;
    const P3D::Battle::SkillDef* baseAttackAction = nullptr;
    const P3D::Battle::CharacterProfileDef* charDef = nullptr;
    const P3D::Battle::EnemyProfileDef* enemyDef = nullptr;
    std::uint8_t activePersonaIndex = 0;

    /**
     * @brief Returns true if this actor belongs to the enemy team.
     * @return True when participantType is Enemy.
     */
    bool isEnemy() const
    {
        return participantType == P3D::Battle::ParticipantType_Enemy;
    }

    /**
     * @brief Returns true if this party member can join an All-Out Attack.
     * @return True when not an enemy, alive, and not knocked down.
     */
    bool canParticipateInAllOutAttack() const
    {
        return !isEnemy() && hp > 0 && !knockedDown;
    }
};

/**
 * @brief Stateless Persona 3 Reload combat math formulas operating in Q20.12 fixed-point.
 */
struct BattleCalcs
{
    static inline constexpr ae::q20_12_t LEVEL_MULTIPLIERS[24] = {
        ae::q20_12_t{0.5},  ae::q20_12_t{0.51}, ae::q20_12_t{0.53}, ae::q20_12_t{0.59}, ae::q20_12_t{0.66},
        ae::q20_12_t{0.75}, ae::q20_12_t{0.84}, ae::q20_12_t{0.91}, ae::q20_12_t{0.97}, ae::q20_12_t{0.99},
        ae::q20_12_t{1.0},  ae::q20_12_t{1.0},  ae::q20_12_t{1.0},  ae::q20_12_t{1.0},  ae::q20_12_t{1.01},
        ae::q20_12_t{1.03}, ae::q20_12_t{1.09}, ae::q20_12_t{1.16}, ae::q20_12_t{1.25}, ae::q20_12_t{1.34},
        ae::q20_12_t{1.41}, ae::q20_12_t{1.47}, ae::q20_12_t{1.49}, ae::q20_12_t{1.5}};

    static inline constexpr std::uint8_t MAGIC_BOOST_TABLE_HEAL[20] = {
        0,   ///< 1-5
        6,   ///< 6-10
        12,  ///< 11-15
        17,  ///< 16-20
        22,  ///< 21-25
        27,  ///< 26-30
        34,  ///< 31-35
        44,  ///< 36-40
        54,  ///< 41-45
        65,  ///< 46-50
        75,  ///< 51-55
        85,  ///< 56-60
        93,  ///< 61-65
        100, ///< 66-70
        105, ///< 71-75
        110, ///< 76-80
        115, ///< 81-85
        120, ///< 86-90
        125, ///< 91-95
        130  ///< 96-99
    };

    /**
     * @brief Returns the team scaling multiplier (0.6 for enemies, 1.0 for party).
     * @param actor Actor whose team multiplier is queried.
     * @return Team multiplier in Q20.12 fixed-point.
     */
    static ae::q20_12_t getTeamMultiplier(const BattleActor& actor);

    /**
     * @brief Computes pre-variance base damage for a skill or regular attack.
     * @param attacker Attacking actor.
     * @param defender Defending actor.
     * @param skill Skill or basic attack definition being used.
     * @return Base damage in Q20.12 fixed-point (may be <= 0 for Null/Absorb/Repel).
     */
    static ae::q20_12_t calculateBaseDamage(const BattleActor& attacker,
                                            const BattleActor& defender,
                                            const P3D::Battle::SkillDef& skill);

    /**
     * @brief Rolls final integer damage with 95-105% variance, returning 0 for Null/Absorb/<= 0 base.
     * @param attacker Attacking actor.
     * @param defender Defending actor.
     * @param skill Skill or basic attack definition being used.
     * @return Final damage value in [0, 99999].
     */
    static std::uint32_t attack(const BattleActor& attacker,
                                const BattleActor& defender,
                                const P3D::Battle::SkillDef& skill);

    /**
     * @brief Rolls whether an attack or skill hits the defender.
     * @param attacker Attacking actor.
     * @param defender Defending actor.
     * @param skill Skill or basic attack definition being used.
     * @return True if the attack connects.
     */
    static bool hit(const BattleActor& attacker, const BattleActor& defender, const P3D::Battle::SkillDef& skill);

    /**
     * @brief Computes HP restored by a healing skill with 95-105% variance.
     * @param user Actor casting the healing skill.
     * @param skill Healing skill definition.
     * @return Integer HP healed.
     */
    static std::uint32_t healing(const BattleActor& user, const P3D::Battle::SkillDef& skill);

    /**
     * @brief Computes All-Out Attack damage dealt to a single enemy.
     * @param attacker Party leader (MC) actor driving weapon power and strength.
     * @param defender Target enemy actor.
     * @param participantCount Number of active party members participating.
     * @param allOutSkill Optional All-Out Attack SkillDef for affinity lookup.
     * @return Integer damage dealt (0 if base damage <= 0).
     */
    static std::uint32_t allOutAttack(const BattleActor& attacker,
                                      const BattleActor& defender,
                                      std::uint32_t participantCount,
                                      const P3D::Battle::SkillDef* allOutSkill);

    /**
     * @brief Selects Strength (Phys) or Magic (Mag) from the attacker's stats.
     * @param attackerStats Attacker stat block.
     * @param skill Skill definition specifying race.
     * @return Effective offensive stat value.
     */
    static std::uint32_t getAtk(const P3D::Battle::BattleStatsDef& attackerStats, const P3D::Battle::SkillDef& skill);

    /**
     * @brief Looks up the level-difference damage multiplier for attacker vs defender levels.
     * @param attackerLevel Attacker level.
     * @param defenderLevel Defender level.
     * @return Clamped level multiplier in Q20.12 fixed-point.
     */
    static ae::q20_12_t getLevelDifference(std::uint32_t attackerLevel, std::uint32_t defenderLevel);

    /**
     * @brief Computes the elemental affinity multiplier for a defender against a skill.
     * @param defenderStats Defender stat block containing elemental affinities.
     * @param skill Skill definition specifying element.
     * @return Affinity multiplier in Q20.12 fixed-point.
     */
    static ae::q20_12_t getAffinityMtp(const P3D::Battle::BattleStatsDef& defenderStats,
                                       const P3D::Battle::SkillDef& skill);

    /**
     * @brief Maps a raw P3D::Battle::Affinity enum value to its Q20.12 damage multiplier.
     * @param affinity Raw affinity enum value.
     * @return Affinity multiplier in Q20.12 fixed-point.
     */
    static ae::q20_12_t getAffinityMtpByValue(std::uint32_t affinity);

    /**
     * @brief Returns the flat healing bonus granted by the caster's Magic stat.
     * @param magic Caster Magic stat (1-99).
     * @return Additive healing power boost.
     */
    static std::uint8_t getMagicBoostHeal(std::uint8_t magic);

    /**
     * @brief Retrieves a stat block's affinity toward a given element.
     * @param stats Stat block to query.
     * @param element Element enum value.
     * @return Defender's Affinity (defaults to Neutral if out of bounds).
     */
    static P3D::Battle::Affinity getAffinity(const P3D::Battle::BattleStatsDef& stats, P3D::Battle::Element element);
};

/**
 * @brief Resolves a basic weapon attack from user onto target.
 * @param user Attacking actor.
 * @param target Target actor (HP and knockdown state may be modified).
 * @return TurnResult describing hit, HP delta, One More trigger, and action name.
 */
TurnResult resolveAttackAction(BattleActor& user, BattleActor& target);

/**
 * @brief Resolves a Guard action, setting the actor's guarding flag for the turn.
 * @param user Guarding actor.
 * @return TurnResult recording the guard action.
 */
TurnResult resolveGuardAction(BattleActor& user);

/**
 * @brief Resolves a Persona attack or healing skill (cost deduction is handled by the caller).
 * @param user Casting actor.
 * @param target Target actor (falls back to user for self-targeted heals when null).
 * @param skill Skill definition to resolve.
 * @return TurnResult describing hit, HP delta, One More trigger, and skill name.
 */
TurnResult resolvePersonaAction(BattleActor& user, BattleActor* target, const P3D::Battle::SkillDef& skill);

/**
 * @brief Switches an actor to the specified Persona index (or cycles to the next Persona when targetIndex < 0)
 *        and updates active stats.
 * @param user Actor switching Personas.
 * @param db Loaded FlatBuffers BattleDb for Persona lookup.
 * @param targetIndex Target persona slot index, or -1 to advance to the next slot.
 * @return TurnResult with hit=true and the new Persona name on success.
 */
TurnResult resolveSwitchPersona(BattleActor& user, const P3D::Battle::BattleDb& db, int targetIndex = -1);

/**
 * @brief Resolves an enemy AI attack or skill, deducting HP/SP cost and applying Guard reduction.
 * @param enemy Acting enemy actor.
 * @param target Target party actor.
 * @param skill Chosen enemy skill or basic attack.
 * @return TurnResult describing hit, HP delta, One More trigger, and skill name.
 */
TurnResult resolveEnemyAction(BattleActor& enemy, BattleActor& target, const P3D::Battle::SkillDef& skill);

} // namespace p3d
