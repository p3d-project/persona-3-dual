/**
 * @file BattleCalcs.hpp
 * @brief BattleActor ECS component, Reload combat calculations, and action resolvers.
 *
 * Formulas directly preserved from Persona 3 Reload battle math
 * (author: Nolan Kolb / TrueGiles / themoonwalker8692), adapted to read
 * immutable P3D::Battle::*Def FlatBuffers tables zero-copy.
  * @author  Taha Rashid (TheBossT910 / thebosst)
 */

#pragma once

#include "battleDb_generated.h"
#include "types/Types.hpp"

#include <cstdint>
#include <string>

namespace p3d
{

enum class BattleStartCondition : uint8_t
{
    PLAYER_ADVANTAGE,
    ENEMY_ADVANTAGE,
    EVEN
};

struct BattleResult
{
    bool playerDied = false;
};

struct TurnResult
{
    bool hit = false;
    std::int32_t hpDelta = 0; // negative for damage, positive for healing
    bool oneMore = false;
    std::string actionName;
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
    bool oneMore = false;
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

    bool isEnemy() const
    {
        return participantType == P3D::Battle::ParticipantType_Enemy;
    }

    bool canParticipateInAllOutAttack() const
    {
        return !isEnemy() && hp > 0 && !knockedDown;
    }
};

struct BattleCalcs
{
    static const ae::q20_12_t levelMultipliers[24];
    static const std::uint8_t magicBoostTableHeal[20];

    static ae::q20_12_t getTeamMultiplier(const BattleActor& actor);
    static ae::q20_12_t calculateBaseDamage(const BattleActor& attacker,
                                            const BattleActor& defender,
                                            const P3D::Battle::SkillDef& skill);

    static std::uint32_t attack(const BattleActor& attacker,
                                const BattleActor& defender,
                                const P3D::Battle::SkillDef& skill);
    static bool hit(const BattleActor& attacker, const BattleActor& defender, const P3D::Battle::SkillDef& skill);
    static std::uint32_t healing(const BattleActor& user, const P3D::Battle::SkillDef& skill);
    static std::uint32_t allOutAttack(const BattleActor& attacker,
                                      const BattleActor& defender,
                                      std::uint32_t participantCount,
                                      const P3D::Battle::SkillDef* allOutSkill);

    static std::uint32_t getAtk(const P3D::Battle::BattleStatsDef& attackerStats, const P3D::Battle::SkillDef& skill);
    static ae::q20_12_t getLevelDifference(std::uint32_t attackerLevel, std::uint32_t defenderLevel);
    static ae::q20_12_t getAffinityMtp(const P3D::Battle::BattleStatsDef& defenderStats,
                                       const P3D::Battle::SkillDef& skill);
    static ae::q20_12_t getAffinityMtpByValue(std::uint32_t affinity);
    static std::uint8_t getMagicBoostHeal(std::uint8_t magic);
    static P3D::Battle::Affinity getAffinity(const P3D::Battle::BattleStatsDef& stats, P3D::Battle::Element element);
};

// Stateless action resolvers (preserving original AttackAction, Guard, PersonaAction, SwitchPersona, Enemy::resolve)
TurnResult resolveAttackAction(BattleActor& user, BattleActor& target);
TurnResult resolveGuardAction(BattleActor& user);
TurnResult resolvePersonaAction(BattleActor& user, BattleActor* target, const P3D::Battle::SkillDef& skill);
TurnResult resolveSwitchPersona(BattleActor& user, const P3D::Battle::BattleDb& db);
TurnResult resolveEnemyAction(BattleActor& enemy, BattleActor& target, const P3D::Battle::SkillDef& skill);

} // namespace p3d
