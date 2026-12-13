/**
 * @file    BattleCalcs.cpp
 * @brief   Implements Persona 3 Reload damage, hit, heal, and action resolution formulas.
 * @author  Nolan Kolb (TrueGiles / themoonwalker8692)
 */

#include "systems/BattleCalcs.hpp"
#include "utils/MathUtils.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <fpm/math.hpp>

namespace p3d
{
namespace
{
etl::string<32> makeActionName(const flatbuffers::String* str, const char* fallback)
{
    etl::string<32> out;
    if (str && str->size() > 0)
    {
        out.assign(str->c_str(), std::min<std::size_t>(str->size(), out.max_size()));
    }
    else if (fallback)
    {
        out.assign(fallback, std::min<std::size_t>(std::strlen(fallback), out.max_size()));
    }
    return out;
}
} // namespace

ae::q20_12_t BattleCalcs::getTeamMultiplier(const BattleActor& actor)
{
    return actor.isEnemy() ? ae::q20_12_t{0.6} : ae::q20_12_t{1.0};
}

P3D::Battle::Affinity BattleCalcs::getAffinity(const P3D::Battle::BattleStatsDef& stats, P3D::Battle::Element element)
{
    const auto idx = static_cast<flatbuffers::uoffset_t>(element);
    if (!stats.affinities() || idx >= stats.affinities()->size())
    {
        return P3D::Battle::Affinity_Neutral;
    }
    return static_cast<P3D::Battle::Affinity>(stats.affinities()->Get(idx));
}

ae::q20_12_t BattleCalcs::calculateBaseDamage(const BattleActor& attacker,
                                              const BattleActor& defender,
                                              const P3D::Battle::SkillDef& skill)
{
    if (!attacker.stats || !defender.stats || defender.stats->en() == 0)
    {
        return ae::q20_12_t{0};
    }

    const std::uint32_t atk = getAtk(*attacker.stats, skill);
    const ae::q20_12_t levelDifference = getLevelDifference(attacker.lv, defender.lv);
    const ae::q20_12_t affinityMtp = getAffinityMtp(*defender.stats, skill);

    if (attacker.isEnemy())
    {
        const std::uint32_t defArmour = defender.armour ? defender.armour->defense() : 0u;
        const ae::q20_12_t denom{8 * defender.stats->en() + defArmour};
        const ae::q20_12_t core = ae::math::sqrt(ae::math::div(ae::q20_12_t{skill.move_power() * 6 * atk}, denom)) *
                                  ae::q20_12_t{9} * levelDifference;

        if (skill.skill_type() == P3D::Battle::SkillType_RegularAttack)
        {
            return core * affinityMtp;
        }
        if (skill.skill_type() == P3D::Battle::SkillType_Attack ||
            skill.skill_type() == P3D::Battle::SkillType_MultiAttack)
        {
            return (core - ae::q20_12_t{10}) * affinityMtp;
        }
        return ae::q20_12_t{0};
    }

    // PartyMember base damage formula
    const std::uint32_t weaponPower = attacker.weapon ? attacker.weapon->weapon_power() : 0u;
    const std::uint32_t movePower =
        (skill.skill_type() == P3D::Battle::SkillType_RegularAttack) ? (weaponPower / 2) : skill.move_power();

    return fpm::floor(
        ae::math::sqrt(ae::math::div(ae::q20_12_t{movePower * 15 * atk}, ae::q20_12_t{defender.stats->en()})) *
        ae::q20_12_t{2} * levelDifference * affinityMtp);
}

std::uint32_t BattleCalcs::attack(const BattleActor& attacker,
                                  const BattleActor& defender,
                                  const P3D::Battle::SkillDef& skill)
{
    ae::q20_12_t base = calculateBaseDamage(attacker, defender, skill);
    if (base <= ae::q20_12_t{0})
    {
        return 0;
    }
    ae::q20_12_t range = ae::q20_12_t{95} + ae::q20_12_t{(std::rand() % 11)};
    const ae::q20_12_t scaled = fpm::trunc(ae::math::div(base * range, ae::q20_12_t{100}));
    if (scaled <= ae::q20_12_t{0})
    {
        return 0;
    }
    return std::clamp(static_cast<std::uint32_t>(scaled), std::uint32_t{1}, std::uint32_t{99999});
}

bool BattleCalcs::hit(const BattleActor& attacker, const BattleActor& defender, const P3D::Battle::SkillDef& skill)
{
    if (!attacker.stats || !defender.stats)
    {
        return false;
    }

    if (skill.hit_rate() == 100)
    {
        return true;
    }

    ae::q20_12_t baseAccuracy =
        ae::math::div(ae::q20_12_t{attacker.stats->ag() + 200}, ae::q20_12_t{defender.stats->ag() + 200});
    ae::q20_12_t multipliedAccuracy;
    if (attacker.isEnemy())
    {
        const std::uint32_t shoeEvasion = defender.shoe ? defender.shoe->evasion() : 0u;
        ae::q20_12_t shoeMultiplier =
            ae::math::div(ae::q20_12_t{attacker.stats->ag() + 200},
                          ae::math::div(ae::q20_12_t{shoeEvasion}, ae::q20_12_t{2}) + ae::q20_12_t{200});
        multipliedAccuracy = baseAccuracy * ae::q20_12_t{skill.hit_rate()} * shoeMultiplier;
    }
    else
    {
        multipliedAccuracy = baseAccuracy * ae::q20_12_t{skill.hit_rate()};
    }

    multipliedAccuracy = std::clamp(multipliedAccuracy, ae::q20_12_t{50}, ae::q20_12_t{99});
    return multipliedAccuracy > ae::q20_12_t{std::rand() % 100};
}

std::uint32_t BattleCalcs::healing(const BattleActor& user, const P3D::Battle::SkillDef& skill)
{
    if (!user.stats)
    {
        return 0;
    }

    ae::q20_12_t teamMultiplier = getTeamMultiplier(user);
    std::uint8_t magicBoost = getMagicBoostHeal(user.stats->ma());
    ae::q20_12_t base = fpm::floor(ae::q20_12_t{skill.move_power() + magicBoost} * teamMultiplier);
    ae::q20_12_t range = ae::q20_12_t{95} + ae::q20_12_t{(std::rand() % 11)};

    return static_cast<std::uint32_t>(fpm::floor(ae::math::div(base * range, ae::q20_12_t{100})));
}

std::uint32_t BattleCalcs::allOutAttack(const BattleActor& attacker,
                                        const BattleActor& defender,
                                        std::uint32_t participantCount,
                                        const P3D::Battle::SkillDef* allOutSkill)
{
    if (!attacker.stats || !defender.stats || defender.stats->en() == 0)
    {
        return 0;
    }

    ae::q20_12_t levelDifference = getLevelDifference(attacker.lv, defender.lv);
    ae::q20_12_t affinityMtp = allOutSkill ? getAffinityMtp(*defender.stats, *allOutSkill) : ae::q20_12_t{1};
    const std::uint32_t weaponPower = attacker.weapon ? attacker.weapon->weapon_power() : 0u;

    ae::q20_12_t base = fpm::trunc(
        ae::math::sqrt(ae::math::div(ae::q20_12_t{(weaponPower / 2) * 15 * attacker.stats->st()},
                                     ae::q20_12_t{defender.stats->en()})) *
        ae::q20_12_t{1.6} * (levelDifference * levelDifference) * affinityMtp * ae::q20_12_t{participantCount});
    if (base <= ae::q20_12_t{0})
    {
        return 0;
    }

    ae::q20_12_t range = ae::q20_12_t{95} + ae::q20_12_t{(std::rand() % 11)};
    const ae::q20_12_t scaled = fpm::trunc(ae::math::div(base * range, ae::q20_12_t{100}));
    if (scaled <= ae::q20_12_t{0})
    {
        return 0;
    }
    return static_cast<std::uint32_t>(scaled);
}

std::uint32_t BattleCalcs::getAtk(const P3D::Battle::BattleStatsDef& attackerStats, const P3D::Battle::SkillDef& skill)
{
    return skill.skill_race() == P3D::Battle::SkillRace_Phys ? attackerStats.st() : attackerStats.ma();
}

ae::q20_12_t BattleCalcs::getLevelDifference(std::uint32_t attackerLevel, std::uint32_t defenderLevel)
{
    std::int32_t diff = static_cast<std::int32_t>(attackerLevel) - static_cast<std::int32_t>(defenderLevel);
    diff = std::clamp(diff, std::int32_t{-13}, std::int32_t{10});
    /// offset so -13 is 0
    return LEVEL_MULTIPLIERS[diff + 13];
}

ae::q20_12_t BattleCalcs::getAffinityMtpByValue(std::uint32_t affinity)
{
    switch (affinity)
    {
    case P3D::Battle::Affinity_Weak:
        return ae::q20_12_t{1.25};
    case P3D::Battle::Affinity_Resist:
        return ae::q20_12_t{0.5};
    case P3D::Battle::Affinity_Null:
        return ae::q20_12_t{0.0};
    case P3D::Battle::Affinity_Absorb:
        return ae::q20_12_t{-1.0};
    case P3D::Battle::Affinity_Repel:
        return ae::q20_12_t{-2.0}; /// TODO: add repel logic
    case P3D::Battle::Affinity_Neutral:
    default:
        return ae::q20_12_t{1.0};
    }
}

ae::q20_12_t BattleCalcs::getAffinityMtp(const P3D::Battle::BattleStatsDef& defenderStats,
                                         const P3D::Battle::SkillDef& skill)
{
    return getAffinityMtpByValue(static_cast<std::uint32_t>(getAffinity(defenderStats, skill.element())));
}

std::uint8_t BattleCalcs::getMagicBoostHeal(std::uint8_t magic)
{
    std::uint8_t index = (magic > 0) ? static_cast<std::uint8_t>((magic - 1) / 5) : 0;
    index = std::clamp(index, std::uint8_t{0}, std::uint8_t{19});
    return MAGIC_BOOST_TABLE_HEAL[index];
}

TurnResult resolveAttackAction(BattleActor& user, BattleActor& target)
{
    if (!user.baseAttackAction)
    {
        return {false, 0, false, "Miss"};
    }

    const auto& atk = *user.baseAttackAction;
    if (!BattleCalcs::hit(user, target, atk))
    {
        return {false, 0, false, "Miss"};
    }

    const std::uint32_t damage = BattleCalcs::attack(user, target, atk);
    target.hp = (target.hp > static_cast<std::int32_t>(damage)) ? (target.hp - static_cast<std::int32_t>(damage)) : 0;

    bool oneMore = false;
    if (target.stats && BattleCalcs::getAffinity(*target.stats, atk.element()) == P3D::Battle::Affinity_Weak &&
        !target.knockedDown)
    {
        oneMore = true;
        target.knockedDown = true;
    }

    return {true, -static_cast<std::int32_t>(damage), oneMore, makeActionName(atk.name(), "Attack")};
}

TurnResult resolveGuardAction(BattleActor& user)
{
    user.guarding = true;
    return {true, 0, false, "Guard"};
}

TurnResult resolvePersonaAction(BattleActor& user, BattleActor* target, const P3D::Battle::SkillDef& skill)
{
    const etl::string<32> skillName = makeActionName(skill.name(), "Skill");

    if (skill.skill_type() == P3D::Battle::SkillType_Attack || skill.skill_type() == P3D::Battle::SkillType_MultiAttack)
    {
        if (!target)
        {
            return {false, 0, false, "Miss"};
        }

        if (!BattleCalcs::hit(user, *target, skill))
        {
            return {false, 0, false, "Miss"};
        }

        const std::uint32_t damage = BattleCalcs::attack(user, *target, skill);
        target->hp =
            (target->hp > static_cast<std::int32_t>(damage)) ? (target->hp - static_cast<std::int32_t>(damage)) : 0;

        bool oneMore = false;
        if (target->stats && BattleCalcs::getAffinity(*target->stats, skill.element()) == P3D::Battle::Affinity_Weak &&
            !target->knockedDown)
        {
            oneMore = true;
            target->knockedDown = true;
        }

        return {true, -static_cast<std::int32_t>(damage), oneMore, skillName};
    }

    if (skill.skill_type() == P3D::Battle::SkillType_Heal || skill.skill_type() == P3D::Battle::SkillType_MultiHeal)
    {
        const std::uint32_t healed = BattleCalcs::healing(user, skill);
        BattleActor& healTarget = target ? *target : user;
        const std::int32_t hpBefore = healTarget.hp;
        healTarget.hp = std::min(healTarget.maxHp, healTarget.hp + static_cast<std::int32_t>(healed));
        const std::int32_t actualHealed = healTarget.hp - hpBefore;
        return {true, actualHealed, false, skillName};
    }

    return {false, 0, false, skillName};
}

TurnResult resolveSwitchPersona(BattleActor& user, const P3D::Battle::BattleDb& db, int targetIndex)
{
    if (!user.charDef || !user.charDef->persona_ids() || user.charDef->persona_ids()->size() <= 1 || !db.personas())
    {
        return {false, 0, false, ""};
    }

    const auto count = user.charDef->persona_ids()->size();
    std::uint8_t nextIdx = 0;
    if (targetIndex < 0)
    {
        nextIdx = static_cast<std::uint8_t>((user.activePersonaIndex + 1) % count);
    }
    else if (static_cast<flatbuffers::uoffset_t>(targetIndex) < count)
    {
        nextIdx = static_cast<std::uint8_t>(targetIndex);
    }
    else
    {
        return {false, 0, false, ""};
    }

    const auto* nextId = user.charDef->persona_ids()->Get(nextIdx);
    if (nextId)
    {
        if (const auto* persona = db.personas()->LookupByKey(nextId->c_str()))
        {
            user.activePersonaIndex = nextIdx;
            user.stats = persona->stats();
            return {true, 0, false, makeActionName(persona->name(), "Switch")};
        }
    }
    return {false, 0, false, ""};
}

TurnResult resolveEnemyAction(BattleActor& enemy, BattleActor& target, const P3D::Battle::SkillDef& skill)
{
    const etl::string<32> skillName = makeActionName(skill.name(), "Attack");

    std::int32_t* resource = (skill.skill_race() == P3D::Battle::SkillRace_Mag) ? &enemy.sp : &enemy.hp;
    if (*resource < skill.cost())
    {
        return {false, 0, false, skillName};
    }

    *resource -= skill.cost();
    if (!BattleCalcs::hit(enemy, target, skill))
    {
        return {false, 0, false, "Miss"};
    }

    std::uint32_t damage = BattleCalcs::attack(enemy, target, skill);
    if (target.guarding)
    {
        damage = static_cast<std::uint32_t>(ae::math::div(ae::q20_12_t{damage} * ae::q20_12_t{2}, ae::q20_12_t{5}));
    }

    target.hp = (target.hp > static_cast<std::int32_t>(damage)) ? (target.hp - static_cast<std::int32_t>(damage)) : 0;

    bool oneMoreResult = false;
    if (target.stats && BattleCalcs::getAffinity(*target.stats, skill.element()) == P3D::Battle::Affinity_Weak &&
        !target.knockedDown && !target.guarding)
    {
        oneMoreResult = true;
        target.knockedDown = true;
    }

    return {true, -static_cast<std::int32_t>(damage), oneMoreResult, skillName};
}

} // namespace p3d
