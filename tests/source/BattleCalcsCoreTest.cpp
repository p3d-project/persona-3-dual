#include "data/BattleDb.hpp"
#include "systems/BattleCalcs.hpp"

#include <entt/entt.hpp>
#include <gtest/gtest.h>
#include <string>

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

TEST(BattleCalcsCore, ZeroCopyBattleActorResolvesWeaknessGuardAndPersonaSwitch)
{
    entt::registry reg;
    ASSERT_TRUE(p3d::db::loadBattleDb(reg, std::string(P3D_DATA_DIR) + "/db/battle_db.bin"));
    const auto* db = p3d::db::getBattleDb(reg);
    ASSERT_NE(db, nullptr);

    const auto* playerDef = db->characters()->LookupByKey("player");
    const auto* orpheus = db->personas()->LookupByKey("orpheus");
    const auto* mayaDef = db->enemies()->LookupByKey("cowardly_maya");
    const auto* agi = db->skills()->LookupByKey("agi");
    const auto* dia = db->skills()->LookupByKey("dia");
    ASSERT_NE(playerDef, nullptr);
    ASSERT_NE(orpheus, nullptr);
    ASSERT_NE(mayaDef, nullptr);
    ASSERT_NE(agi, nullptr);
    ASSERT_NE(dia, nullptr);

    p3d::BattleActor playerActor{};
    playerActor.name = playerDef->name()->c_str();
    playerActor.participantType = playerDef->participant_type();
    playerActor.maxHp = static_cast<std::int32_t>(playerDef->max_hp());
    playerActor.hp = 30;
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

    // Cowardly Maya is Weak to Fire (Agi) -> base damage > 0
    EXPECT_GT(p3d::BattleCalcs::calculateBaseDamage(playerActor, mayaActor, *agi), ae::q20_12_t{0});

    // Dia heals player HP
    const auto healRes = p3d::resolvePersonaAction(playerActor, &playerActor, *dia);
    EXPECT_TRUE(healRes.hit);
    EXPECT_GT(healRes.hpDelta, 0);
    EXPECT_GT(playerActor.hp, 30);

    // Guard sets guarding flag
    const auto guardRes = p3d::resolveGuardAction(playerActor);
    EXPECT_TRUE(guardRes.hit);
    EXPECT_TRUE(playerActor.guarding);

    // SwitchPersona swaps Orpheus -> Forneus zero-copy
    const auto switchRes = p3d::resolveSwitchPersona(playerActor, *db);
    EXPECT_TRUE(switchRes.hit);
    EXPECT_EQ(playerActor.activePersonaIndex, 1u);
    EXPECT_EQ(switchRes.actionName, "Forneus");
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
    std::vector<std::uint8_t> affinities(11, static_cast<std::uint8_t>(P3D::Battle::Affinity_Neutral));
    affinities[static_cast<std::size_t>(P3D::Battle::Element_Fire)] =
        static_cast<std::uint8_t>(P3D::Battle::Affinity_Null);
    const auto affVec = fbb.CreateVector(affinities);
    const auto statsOff = P3D::Battle::CreateBattleStatsDef(fbb, 10, 10, 10, 10, 10, affVec);
    fbb.Finish(statsOff);
    const auto* nullStats = flatbuffers::GetRoot<P3D::Battle::BattleStatsDef>(fbb.GetBufferPointer());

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
    std::vector<std::uint8_t> affinities(11, static_cast<std::uint8_t>(P3D::Battle::Affinity_Neutral));
    affinities[static_cast<std::size_t>(P3D::Battle::Element_Fire)] =
        static_cast<std::uint8_t>(P3D::Battle::Affinity_Absorb);
    const auto affVec = fbb.CreateVector(affinities);
    const auto statsOff = P3D::Battle::CreateBattleStatsDef(fbb, 10, 10, 10, 10, 10, affVec);
    fbb.Finish(statsOff);
    const auto* absorbStats = flatbuffers::GetRoot<P3D::Battle::BattleStatsDef>(fbb.GetBufferPointer());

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
