#include "data/BattleDb.hpp"
#include "systems/BattleCalcs.hpp"
#include "utils/MathUtils.hpp"

#include <cstdint>
#include <cstdlib>
#include <entt/entt.hpp>
#include <fpm/math.hpp>
#include <gtest/gtest.h>
#include <string>
#include <vector>

namespace
{
// Finds a deterministic seed whose first `std::rand() % 100` roll is strictly below 50.
// Because BattleCalcs::hit clamps accuracy to [50, 99], seeding with this value guarantees
// a hit across all C standard library RNG implementations.
unsigned findGuaranteedHitSeed()
{
    for (unsigned seed = 1; seed < 100000; ++seed)
    {
        std::srand(seed);
        if ((std::rand() % 100) < 50)
        {
            return seed;
        }
    }
    return 1;
}

const P3D::Battle::BattleStatsDef* buildStatsWithElementAffinity(flatbuffers::FlatBufferBuilder& fbb,
                                                                 std::uint32_t st,
                                                                 std::uint32_t ma,
                                                                 std::uint32_t en,
                                                                 std::uint32_t ag,
                                                                 std::uint32_t lu,
                                                                 P3D::Battle::Element element,
                                                                 P3D::Battle::Affinity affinity)
{
    std::vector<std::uint8_t> affinities(11, static_cast<std::uint8_t>(P3D::Battle::Affinity_Neutral));
    affinities[static_cast<std::size_t>(element)] = static_cast<std::uint8_t>(affinity);
    const auto affVec = fbb.CreateVector(affinities);
    const auto statsOff = P3D::Battle::CreateBattleStatsDef(fbb, st, ma, en, ag, lu, affVec);
    fbb.Finish(statsOff);
    return flatbuffers::GetRoot<P3D::Battle::BattleStatsDef>(fbb.GetBufferPointer());
}

p3d::BattleActor makeCharacterActor(const P3D::Battle::BattleDb& db, const char* charKey)
{
    const auto* def = db.characters()->LookupByKey(charKey);
    p3d::BattleActor actor{};
    if (!def)
    {
        return actor;
    }
    actor.name = def->name()->c_str();
    actor.participantType = def->participant_type();
    actor.maxHp = static_cast<std::int32_t>(def->max_hp());
    actor.hp = actor.maxHp;
    actor.maxSp = static_cast<std::int32_t>(def->max_sp());
    actor.sp = actor.maxSp;
    actor.lv = def->lv();
    actor.weapon = db.weapons()->LookupByKey(def->weapon_id()->c_str());
    actor.armour = db.armours()->LookupByKey(def->armour_id()->c_str());
    actor.shoe = db.shoes()->LookupByKey(def->shoe_id()->c_str());
    actor.baseAttackAction = db.skills()->LookupByKey(def->base_attack_skill_id()->c_str());
    actor.charDef = def;
    if (def->persona_ids() && def->persona_ids()->size() > 0)
    {
        if (const auto* persona = db.personas()->LookupByKey(def->persona_ids()->Get(0)->c_str()))
        {
            actor.stats = persona->stats();
        }
    }
    return actor;
}

p3d::BattleActor makeEnemyActor(const P3D::Battle::BattleDb& db, const char* enemyKey)
{
    const auto* def = db.enemies()->LookupByKey(enemyKey);
    p3d::BattleActor actor{};
    if (!def)
    {
        return actor;
    }
    actor.name = def->name()->c_str();
    actor.participantType = P3D::Battle::ParticipantType_Enemy;
    actor.maxHp = static_cast<std::int32_t>(def->max_hp());
    actor.hp = actor.maxHp;
    actor.maxSp = static_cast<std::int32_t>(def->max_sp());
    actor.sp = actor.maxSp;
    actor.lv = def->lv();
    actor.stats = def->stats();
    actor.armour = db.armours()->LookupByKey(def->armour_id()->c_str());
    actor.shoe = db.shoes()->LookupByKey(def->shoe_id()->c_str());
    actor.baseAttackAction = db.skills()->LookupByKey(def->base_attack_skill_id()->c_str());
    actor.enemyDef = def;
    return actor;
}
} // namespace

TEST(BattleCalcsCore, LevelDifferenceUsesCenterValueAtParity)
{
    EXPECT_EQ(p3d::BattleCalcs::getLevelDifference(40, 40), ae::q20_12_t{1.0});
}

TEST(BattleCalcsCore, LevelDifferenceClampsLowAndHighBounds)
{
    EXPECT_EQ(p3d::BattleCalcs::getLevelDifference(1, 99), ae::q20_12_t{0.5});
    EXPECT_EQ(p3d::BattleCalcs::getLevelDifference(99, 1), ae::q20_12_t{1.5});
}

TEST(BattleCalcsCore, LevelDifferenceUsesKnownTablePoint)
{
    EXPECT_EQ(p3d::BattleCalcs::getLevelDifference(20, 25), ae::q20_12_t{0.97});
}

TEST(BattleCalcsCore, AffinityMultiplierMatchesBattleAffinityMapping)
{
    EXPECT_EQ(p3d::BattleCalcs::getAffinityMtpByValue(0), ae::q20_12_t{1.0});
    EXPECT_EQ(p3d::BattleCalcs::getAffinityMtpByValue(1), ae::q20_12_t{1.25});
    EXPECT_EQ(p3d::BattleCalcs::getAffinityMtpByValue(2), ae::q20_12_t{0.5});
    EXPECT_EQ(p3d::BattleCalcs::getAffinityMtpByValue(3), ae::q20_12_t{0.0});
    EXPECT_EQ(p3d::BattleCalcs::getAffinityMtpByValue(4), ae::q20_12_t{-1.0});
    EXPECT_EQ(p3d::BattleCalcs::getAffinityMtpByValue(5), ae::q20_12_t{-2.0});
}

TEST(BattleCalcsCore, AffinityMultiplierDefaultsToNeutralForUnknownValues)
{
    EXPECT_EQ(p3d::BattleCalcs::getAffinityMtpByValue(999), ae::q20_12_t{1.0});
}

TEST(BattleCalcsCore, TeamMultiplierReturnsExactFixedPointValues)
{
    p3d::BattleActor playerActor{};
    playerActor.participantType = P3D::Battle::ParticipantType_Player;
    EXPECT_EQ(p3d::BattleCalcs::getTeamMultiplier(playerActor), ae::q20_12_t{1.0});

    p3d::BattleActor partyActor{};
    partyActor.participantType = P3D::Battle::ParticipantType_Party;
    EXPECT_EQ(p3d::BattleCalcs::getTeamMultiplier(partyActor), ae::q20_12_t{1.0});

    p3d::BattleActor enemyActor{};
    enemyActor.participantType = P3D::Battle::ParticipantType_Enemy;
    EXPECT_EQ(p3d::BattleCalcs::getTeamMultiplier(enemyActor), ae::q20_12_t{0.6});
}

TEST(BattleCalcsCore, WeaknessScalesDamageBy125PercentAndTriggersOneMoreAndKnockdown)
{
    entt::registry reg;
    ASSERT_TRUE(p3d::db::loadBattleDb(reg, std::string(P3D_DATA_DIR) + "/db/battle_db.bin"));
    const auto* db = p3d::db::getBattleDb(reg);
    ASSERT_NE(db, nullptr);

    const auto* agi = db->skills()->LookupByKey("agi");
    ASSERT_NE(agi, nullptr);

    p3d::BattleActor playerActor = makeCharacterActor(*db, "player");
    p3d::BattleActor mayaActor = makeEnemyActor(*db, "cowardly_maya");
    ASSERT_NE(playerActor.stats, nullptr);
    ASSERT_NE(mayaActor.stats, nullptr);

    // Build an otherwise identical Neutral-to-Fire defender to verify 1.25x weakness multiplier
    flatbuffers::FlatBufferBuilder fbb;
    const auto* neutralStats = buildStatsWithElementAffinity(fbb,
                                                             mayaActor.stats->st(),
                                                             mayaActor.stats->ma(),
                                                             mayaActor.stats->en(),
                                                             mayaActor.stats->ag(),
                                                             mayaActor.stats->lu(),
                                                             P3D::Battle::Element_Fire,
                                                             P3D::Battle::Affinity_Neutral);
    p3d::BattleActor neutralMaya = mayaActor;
    neutralMaya.stats = neutralStats;

    const ae::q20_12_t neutralBase = p3d::BattleCalcs::calculateBaseDamage(playerActor, neutralMaya, *agi);
    const ae::q20_12_t weakBase = p3d::BattleCalcs::calculateBaseDamage(playerActor, mayaActor, *agi);
    const ae::q20_12_t preAffinity =
        ae::math::sqrt(ae::math::div(ae::q20_12_t{agi->move_power() * 15u * playerActor.stats->ma()},
                                     ae::q20_12_t{mayaActor.stats->en()})) *
        ae::q20_12_t{2} * p3d::BattleCalcs::getLevelDifference(playerActor.lv, mayaActor.lv);
    EXPECT_EQ(neutralBase, fpm::floor(preAffinity));
    EXPECT_EQ(weakBase, fpm::floor(preAffinity * ae::q20_12_t{1.25}));
    EXPECT_GT(weakBase, neutralBase);

    // Deterministic RNG seed guarantees a hit; assert One More! and knockdown directly
    const unsigned hitSeed = findGuaranteedHitSeed();
    std::srand(hitSeed);
    const auto atkRes = p3d::resolvePersonaAction(playerActor, &mayaActor, *agi);
    ASSERT_TRUE(atkRes.hit);
    EXPECT_LT(atkRes.hpDelta, 0);
    EXPECT_EQ(mayaActor.hp, mayaActor.maxHp + atkRes.hpDelta);
    EXPECT_TRUE(atkRes.oneMore);
    EXPECT_TRUE(mayaActor.knockedDown);
    EXPECT_EQ(atkRes.actionName, "Agi");

    // Hitting an already knocked-down enemy does not award another One More!
    std::srand(hitSeed);
    const auto repeatRes = p3d::resolvePersonaAction(playerActor, &mayaActor, *agi);
    ASSERT_TRUE(repeatRes.hit);
    EXPECT_LT(repeatRes.hpDelta, 0);
    EXPECT_FALSE(repeatRes.oneMore);
    EXPECT_TRUE(mayaActor.knockedDown);
}

TEST(BattleCalcsCore, EnemyActionRequiresSpAndRespectsGuardAndWeakness)
{
    entt::registry reg;
    ASSERT_TRUE(p3d::db::loadBattleDb(reg, std::string(P3D_DATA_DIR) + "/db/battle_db.bin"));
    const auto* db = p3d::db::getBattleDb(reg);
    ASSERT_NE(db, nullptr);

    const auto* agi = db->skills()->LookupByKey("agi");
    const auto* forneus = db->personas()->LookupByKey("forneus");
    ASSERT_NE(agi, nullptr);
    ASSERT_NE(forneus, nullptr);

    p3d::BattleActor playerActor = makeCharacterActor(*db, "player");
    // Equip Forneus (Weak to Fire) so Merciless Maya's Agi hits player weakness
    playerActor.activePersonaIndex = 1;
    playerActor.stats = forneus->stats();

    p3d::BattleActor mayaActor = makeEnemyActor(*db, "merciless_maya");
    ASSERT_GT(mayaActor.maxSp, agi->cost());

    // Zero SP prevents casting a Magic skill
    mayaActor.sp = 0;
    const auto noSpRes = p3d::resolveEnemyAction(mayaActor, playerActor, *agi);
    EXPECT_FALSE(noSpRes.hit);
    EXPECT_EQ(noSpRes.hpDelta, 0);
    EXPECT_EQ(playerActor.hp, playerActor.maxHp);

    // Initialize enemy SP so resolveEnemyAction executes hit, damage, weakness, and guard paths
    mayaActor.sp = mayaActor.maxSp;
    const unsigned hitSeed = findGuaranteedHitSeed();

    std::srand(hitSeed);
    const auto unguardedRes = p3d::resolveEnemyAction(mayaActor, playerActor, *agi);
    ASSERT_TRUE(unguardedRes.hit);
    EXPECT_EQ(mayaActor.sp, mayaActor.maxSp - agi->cost());
    EXPECT_LT(unguardedRes.hpDelta, 0);
    EXPECT_TRUE(unguardedRes.oneMore);
    EXPECT_TRUE(playerActor.knockedDown);

    const std::uint32_t unguardedDamage = static_cast<std::uint32_t>(-unguardedRes.hpDelta);
    ASSERT_GT(unguardedDamage, 0u);

    // Reset player state and Guard -> damage reduced to 2/5 and knockdown/One More prevented
    playerActor.hp = playerActor.maxHp;
    playerActor.knockedDown = false;
    const auto guardRes = p3d::resolveGuardAction(playerActor);
    EXPECT_TRUE(guardRes.hit);
    EXPECT_TRUE(playerActor.guarding);

    std::srand(hitSeed);
    const auto guardedRes = p3d::resolveEnemyAction(mayaActor, playerActor, *agi);
    ASSERT_TRUE(guardedRes.hit);
    EXPECT_EQ(mayaActor.sp, mayaActor.maxSp - 2 * agi->cost());
    const std::uint32_t expectedGuardedDamage =
        static_cast<std::uint32_t>(ae::math::div(ae::q20_12_t{unguardedDamage} * ae::q20_12_t{2}, ae::q20_12_t{5}));
    EXPECT_EQ(-guardedRes.hpDelta, static_cast<std::int32_t>(expectedGuardedDamage));
    EXPECT_LT(-guardedRes.hpDelta, static_cast<std::int32_t>(unguardedDamage));
    EXPECT_EQ(playerActor.hp, playerActor.maxHp - static_cast<std::int32_t>(expectedGuardedDamage));
    EXPECT_FALSE(guardedRes.oneMore);
    EXPECT_FALSE(playerActor.knockedDown);
}

TEST(BattleCalcsCore, HealingClampsOverhealAndReportsActualHpDelta)
{
    entt::registry reg;
    ASSERT_TRUE(p3d::db::loadBattleDb(reg, std::string(P3D_DATA_DIR) + "/db/battle_db.bin"));
    const auto* db = p3d::db::getBattleDb(reg);
    ASSERT_NE(db, nullptr);

    const auto* dia = db->skills()->LookupByKey("dia");
    ASSERT_NE(dia, nullptr);

    p3d::BattleActor playerActor = makeCharacterActor(*db, "player");
    ASSERT_GT(playerActor.maxHp, 10);

    // Dia heals ~50 HP, so missing only 5 HP must clamp actualHealed to 5
    const std::int32_t hpBefore = playerActor.maxHp - 5;
    playerActor.hp = hpBefore;
    std::srand(1);
    const auto clampedRes = p3d::resolvePersonaAction(playerActor, &playerActor, *dia);
    EXPECT_TRUE(clampedRes.hit);
    EXPECT_EQ(playerActor.hp, playerActor.maxHp);
    EXPECT_EQ(clampedRes.hpDelta, playerActor.hp - hpBefore);
    EXPECT_EQ(clampedRes.hpDelta, 5);

    // Healing at full HP reports 0 actual HP gained
    std::srand(1);
    const auto fullRes = p3d::resolvePersonaAction(playerActor, &playerActor, *dia);
    EXPECT_TRUE(fullRes.hit);
    EXPECT_EQ(playerActor.hp, playerActor.maxHp);
    EXPECT_EQ(fullRes.hpDelta, 0);
}

TEST(BattleCalcsCore, TeamMultiplierAndMagicBoostHealBounds)
{
    p3d::BattleActor partyActor{};
    partyActor.participantType = P3D::Battle::ParticipantType_Party;
    p3d::BattleActor enemyActor{};
    enemyActor.participantType = P3D::Battle::ParticipantType_Enemy;

    EXPECT_EQ(p3d::BattleCalcs::getTeamMultiplier(partyActor), ae::q20_12_t{1.0});
    EXPECT_NE(p3d::BattleCalcs::getTeamMultiplier(enemyActor), ae::q20_12_t{0.0});

    EXPECT_EQ(p3d::BattleCalcs::getMagicBoostHeal(1), 0u);
    EXPECT_EQ(p3d::BattleCalcs::getMagicBoostHeal(5), 0u);
    EXPECT_GT(p3d::BattleCalcs::getMagicBoostHeal(10), 0u);
    EXPECT_GE(p3d::BattleCalcs::getMagicBoostHeal(99), p3d::BattleCalcs::getMagicBoostHeal(50));
}

TEST(BattleCalcsCore, AllOutAttackAndBasicAttackResolvers)
{
    entt::registry reg;
    ASSERT_TRUE(p3d::db::loadBattleDb(reg, std::string(P3D_DATA_DIR) + "/db/battle_db.bin"));
    const auto* db = p3d::db::getBattleDb(reg);
    ASSERT_NE(db, nullptr);

    const auto* playerDef = db->characters()->LookupByKey("player");
    const auto* orpheus = db->personas()->LookupByKey("orpheus");
    const auto* mayaDef = db->enemies()->LookupByKey("cowardly_maya");
    const auto* agi = db->skills()->LookupByKey("agi");
    ASSERT_NE(playerDef, nullptr);
    ASSERT_NE(orpheus, nullptr);
    ASSERT_NE(mayaDef, nullptr);
    ASSERT_NE(agi, nullptr);

    p3d::BattleActor playerActor{};
    playerActor.name = playerDef->name()->c_str();
    playerActor.participantType = P3D::Battle::ParticipantType_Party;
    playerActor.maxHp = static_cast<std::int32_t>(playerDef->max_hp());
    playerActor.hp = playerActor.maxHp;
    playerActor.lv = playerDef->lv();
    playerActor.stats = orpheus->stats();
    playerActor.weapon = db->weapons()->LookupByKey(playerDef->weapon_id()->c_str());
    playerActor.armour = db->armours()->LookupByKey(playerDef->armour_id()->c_str());
    playerActor.shoe = db->shoes()->LookupByKey(playerDef->shoe_id()->c_str());
    playerActor.baseAttackAction = db->skills()->LookupByKey(playerDef->base_attack_skill_id()->c_str());
    playerActor.charDef = playerDef;

    p3d::BattleActor mayaActor{};
    mayaActor.name = mayaDef->name()->c_str();
    mayaActor.participantType = P3D::Battle::ParticipantType_Enemy;
    mayaActor.maxHp = static_cast<std::int32_t>(mayaDef->max_hp());
    mayaActor.hp = mayaActor.maxHp;
    mayaActor.lv = mayaDef->lv();
    mayaActor.stats = mayaDef->stats();
    mayaActor.armour = db->armours()->LookupByKey(mayaDef->armour_id()->c_str());
    mayaActor.shoe = db->shoes()->LookupByKey(mayaDef->shoe_id()->c_str());
    mayaActor.enemyDef = mayaDef;

    // All-Out Attack scales with participant count
    const std::uint32_t aoa1 = p3d::BattleCalcs::allOutAttack(playerActor, mayaActor, 1, nullptr);
    const std::uint32_t aoa4 = p3d::BattleCalcs::allOutAttack(playerActor, mayaActor, 4, nullptr);
    EXPECT_GT(aoa1, 0u);
    EXPECT_GT(aoa4, aoa1);

    // Basic attack resolver reduces target HP when it hits (seed deterministic)
    std::srand(1);
    const auto atkRes = p3d::resolveAttackAction(playerActor, mayaActor);
    EXPECT_FALSE(atkRes.actionName.empty());
    if (atkRes.hit)
    {
        EXPECT_LT(atkRes.hpDelta, 0);
        EXPECT_LT(mayaActor.hp, mayaActor.maxHp);
    }

    // Enemy action resolver returns a valid TurnResult
    const auto enemyRes = p3d::resolveEnemyAction(mayaActor, playerActor, *agi);
    EXPECT_FALSE(enemyRes.actionName.empty());
}

TEST(BattleCalcsCore, AttackReturnsZeroForNullAffinity)
{
    entt::registry reg;
    ASSERT_TRUE(p3d::db::loadBattleDb(reg, std::string(P3D_DATA_DIR) + "/db/battle_db.bin"));
    const auto* db = p3d::db::getBattleDb(reg);
    ASSERT_NE(db, nullptr);

    const auto* orpheus = db->personas()->LookupByKey("orpheus");
    const auto* agi = db->skills()->LookupByKey("agi");
    ASSERT_NE(orpheus, nullptr);
    ASSERT_NE(agi, nullptr);

    flatbuffers::FlatBufferBuilder fbb;
    const auto* nullStats =
        buildStatsWithElementAffinity(fbb, 10, 10, 10, 10, 10, P3D::Battle::Element_Fire, P3D::Battle::Affinity_Null);

    p3d::BattleActor attacker{};
    attacker.participantType = P3D::Battle::ParticipantType_Player;
    attacker.lv = 10;
    attacker.stats = orpheus->stats();

    p3d::BattleActor defender{};
    defender.participantType = P3D::Battle::ParticipantType_Enemy;
    defender.lv = 10;
    defender.stats = nullStats;

    EXPECT_EQ(p3d::BattleCalcs::calculateBaseDamage(attacker, defender, *agi), ae::q20_12_t{0});
    EXPECT_EQ(p3d::BattleCalcs::attack(attacker, defender, *agi), 0u);
}

TEST(BattleCalcsCore, AttackDoesNotUnderflowForAbsorbAffinity)
{
    entt::registry reg;
    ASSERT_TRUE(p3d::db::loadBattleDb(reg, std::string(P3D_DATA_DIR) + "/db/battle_db.bin"));
    const auto* db = p3d::db::getBattleDb(reg);
    ASSERT_NE(db, nullptr);

    const auto* orpheus = db->personas()->LookupByKey("orpheus");
    const auto* agi = db->skills()->LookupByKey("agi");
    ASSERT_NE(orpheus, nullptr);
    ASSERT_NE(agi, nullptr);

    flatbuffers::FlatBufferBuilder fbb;
    const auto* absorbStats =
        buildStatsWithElementAffinity(fbb, 10, 10, 10, 10, 10, P3D::Battle::Element_Fire, P3D::Battle::Affinity_Absorb);

    p3d::BattleActor attacker{};
    attacker.participantType = P3D::Battle::ParticipantType_Player;
    attacker.lv = 10;
    attacker.stats = orpheus->stats();

    p3d::BattleActor defender{};
    defender.participantType = P3D::Battle::ParticipantType_Enemy;
    defender.lv = 10;
    defender.stats = absorbStats;

    EXPECT_LT(p3d::BattleCalcs::calculateBaseDamage(attacker, defender, *agi), ae::q20_12_t{0});
    EXPECT_EQ(p3d::BattleCalcs::attack(attacker, defender, *agi), 0u);
}

TEST(BattleCalcsCore, AttackDoesNotUnderflowForRepelAffinity)
{
    entt::registry reg;
    ASSERT_TRUE(p3d::db::loadBattleDb(reg, std::string(P3D_DATA_DIR) + "/db/battle_db.bin"));
    const auto* db = p3d::db::getBattleDb(reg);
    ASSERT_NE(db, nullptr);

    const auto* orpheus = db->personas()->LookupByKey("orpheus");
    const auto* agi = db->skills()->LookupByKey("agi");
    ASSERT_NE(orpheus, nullptr);
    ASSERT_NE(agi, nullptr);

    flatbuffers::FlatBufferBuilder fbb;
    const auto* repelStats =
        buildStatsWithElementAffinity(fbb, 10, 10, 10, 10, 10, P3D::Battle::Element_Fire, P3D::Battle::Affinity_Repel);

    p3d::BattleActor attacker{};
    attacker.participantType = P3D::Battle::ParticipantType_Player;
    attacker.lv = 10;
    attacker.stats = orpheus->stats();

    p3d::BattleActor defender{};
    defender.participantType = P3D::Battle::ParticipantType_Enemy;
    defender.lv = 10;
    defender.stats = repelStats;

    EXPECT_EQ(p3d::BattleCalcs::getAffinityMtp(*repelStats, *agi), ae::q20_12_t{-2.0});
    EXPECT_LT(p3d::BattleCalcs::calculateBaseDamage(attacker, defender, *agi), ae::q20_12_t{0});
    EXPECT_EQ(p3d::BattleCalcs::attack(attacker, defender, *agi), 0u);
}

TEST(BattleCalcsCore, SwitchPersonaSupportsDefaultCyclingExplicitIndexAndValidation)
{
    entt::registry reg;
    ASSERT_TRUE(p3d::db::loadBattleDb(reg, std::string(P3D_DATA_DIR) + "/db/battle_db.bin"));
    const auto* db = p3d::db::getBattleDb(reg);
    ASSERT_NE(db, nullptr);

    const auto* orpheus = db->personas()->LookupByKey("orpheus");
    const auto* forneus = db->personas()->LookupByKey("forneus");
    ASSERT_NE(orpheus, nullptr);
    ASSERT_NE(forneus, nullptr);

    p3d::BattleActor playerActor = makeCharacterActor(*db, "player");
    EXPECT_EQ(playerActor.activePersonaIndex, 0u);
    EXPECT_EQ(playerActor.stats, orpheus->stats());

    // Default cycling (targetIndex = -1): 0 (Orpheus) -> 1 (Forneus) -> 0 (Orpheus)
    const auto cycle1 = p3d::resolveSwitchPersona(playerActor, *db);
    EXPECT_TRUE(cycle1.hit);
    EXPECT_EQ(playerActor.activePersonaIndex, 1u);
    EXPECT_EQ(playerActor.stats, forneus->stats());
    EXPECT_EQ(cycle1.actionName, "Forneus");

    const auto cycle2 = p3d::resolveSwitchPersona(playerActor, *db);
    EXPECT_TRUE(cycle2.hit);
    EXPECT_EQ(playerActor.activePersonaIndex, 0u);
    EXPECT_EQ(playerActor.stats, orpheus->stats());
    EXPECT_EQ(cycle2.actionName, "Orpheus");

    // Explicit targetIndex selection
    const auto explicit1 = p3d::resolveSwitchPersona(playerActor, *db, 1);
    EXPECT_TRUE(explicit1.hit);
    EXPECT_EQ(playerActor.activePersonaIndex, 1u);
    EXPECT_EQ(playerActor.stats, forneus->stats());
    EXPECT_EQ(explicit1.actionName, "Forneus");

    const auto explicit0 = p3d::resolveSwitchPersona(playerActor, *db, 0);
    EXPECT_TRUE(explicit0.hit);
    EXPECT_EQ(playerActor.activePersonaIndex, 0u);
    EXPECT_EQ(playerActor.stats, orpheus->stats());
    EXPECT_EQ(explicit0.actionName, "Orpheus");

    // Out-of-bounds targetIndex fails without mutating active persona
    const auto invalid = p3d::resolveSwitchPersona(playerActor, *db, 5);
    EXPECT_FALSE(invalid.hit);
    EXPECT_EQ(playerActor.activePersonaIndex, 0u);
    EXPECT_EQ(playerActor.stats, orpheus->stats());

    // Single-persona party member cannot switch
    p3d::BattleActor junpeiActor = makeCharacterActor(*db, "junpei");
    const auto singleRes = p3d::resolveSwitchPersona(junpeiActor, *db);
    EXPECT_FALSE(singleRes.hit);
    EXPECT_EQ(junpeiActor.activePersonaIndex, 0u);
}
