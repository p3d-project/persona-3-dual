#include "systems/BattleSystem.hpp"
#include "data/AssetDb.hpp"
#include "data/BattleDb.hpp"
#include "ui/UI.hpp"
#include "utils/IOUtils.hpp"
#include "utils/MathUtils.hpp"

#include <cstdint>
#include <cstdlib>
#include <entt/entt.hpp>
#include <etl/span.h>
#include <gtest/gtest.h>
#include <string>

namespace
{
// Finds a deterministic seed whose first `std::rand() % 100` roll is strictly below 50.
// BattleCalcs::hit clamps accuracy to [50, 99], so this guarantees a hit across platforms.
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

class BattleSystemTest : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        prevBasePath = aegis::io::getBasePath();
        aegis::io::setBasePath(std::string(P3D_DATA_DIR) + "/");
        ASSERT_TRUE(p3d::db::loadAssetsDb(reg, std::string(P3D_DATA_DIR) + "/db/assets_db.bin"));
        ASSERT_TRUE(p3d::db::loadBattleDb(reg, std::string(P3D_DATA_DIR) + "/db/battle_db.bin"));
        ASSERT_TRUE(loadUIScreen(reg, "battle_menu", std::string(P3D_DATA_DIR) + "/ui/battle_menu.bin"));
        ASSERT_TRUE(loadUIScreen(reg, "menu_hud", std::string(P3D_DATA_DIR) + "/ui/menu_hud.bin"));
    }

    void TearDown() override
    {
        aegis::io::setBasePath(prevBasePath);
    }

    p3d::BattleContext& ctx()
    {
        return reg.ctx().get<p3d::BattleContext>();
    }

    p3d::BattleActor* findActorByName(const char* name)
    {
        for (entt::entity e : ctx().turnOrder)
        {
            auto* a = reg.try_get<p3d::BattleActor>(e);
            if (a && std::string(a->name) == name)
            {
                return a;
            }
        }
        return nullptr;
    }

    entt::registry reg;
    std::string prevBasePath;
};
} // namespace

TEST_F(BattleSystemTest, TurnOrderAdvantagePartitioningAndSharedPartyAgilityBoost)
{
    const char* party[] = {"junpei", "yukari"};
    const char* enemies[] = {"cowardly_maya", "merciless_maya"};

    // 1. PLAYER_ADVANTAGE: all party actors precede all enemies
    std::srand(17);
    ASSERT_TRUE(p3d::startBattle(reg, "player", party, enemies, p3d::BattleStartCondition::PLAYER_ADVANTAGE));
    ASSERT_TRUE(p3d::isBattleActive(reg));
    {
        const auto& c = ctx();
        ASSERT_EQ(c.turnOrder.size(), 5u);
        EXPECT_EQ(c.phase, p3d::BattlePhase::CHOOSE_ACTION);

        for (std::size_t i = 0; i < 3; ++i)
        {
            EXPECT_FALSE(reg.get<p3d::BattleActor>(c.turnOrder[i]).isEnemy());
        }
        for (std::size_t i = 3; i < 5; ++i)
        {
            EXPECT_TRUE(reg.get<p3d::BattleActor>(c.turnOrder[i]).isEnemy());
        }
        for (std::size_t i = 0; i + 1 < 3; ++i)
        {
            EXPECT_GE(reg.get<p3d::BattleActor>(c.turnOrder[i]).currentTurnOrderAgility,
                      reg.get<p3d::BattleActor>(c.turnOrder[i + 1]).currentTurnOrderAgility);
        }
        EXPECT_GE(reg.get<p3d::BattleActor>(c.turnOrder[3]).currentTurnOrderAgility,
                  reg.get<p3d::BattleActor>(c.turnOrder[4]).currentTurnOrderAgility);
    }

    // 2. ENEMY_ADVANTAGE: all enemies precede all party actors
    std::srand(17);
    ASSERT_TRUE(p3d::startBattle(reg, "player", party, enemies, p3d::BattleStartCondition::ENEMY_ADVANTAGE));
    {
        const auto& c = ctx();
        ASSERT_EQ(c.turnOrder.size(), 5u);
        EXPECT_EQ(c.phase, p3d::BattlePhase::ENEMY_TURN);

        for (std::size_t i = 0; i < 2; ++i)
        {
            EXPECT_TRUE(reg.get<p3d::BattleActor>(c.turnOrder[i]).isEnemy());
        }
        for (std::size_t i = 2; i < 5; ++i)
        {
            EXPECT_FALSE(reg.get<p3d::BattleActor>(c.turnOrder[i]).isEnemy());
        }
    }

    // 3. EVEN: globally sorted descending and all party members share one single partyBoost roll
    constexpr unsigned boostSeed = 42;
    std::srand(boostSeed);
    const int expectedRoll = std::rand() % 200;
    const ae::q20_12_t expectedBoost =
        ae::q20_12_t{1.2} + ae::math::div(ae::q20_12_t{expectedRoll}, ae::q20_12_t{1000});

    std::srand(boostSeed);
    ASSERT_TRUE(p3d::startBattle(reg, "player", party, enemies, p3d::BattleStartCondition::EVEN));
    {
        const auto& c = ctx();
        ASSERT_EQ(c.turnOrder.size(), 5u);

        for (std::size_t i = 0; i + 1 < c.turnOrder.size(); ++i)
        {
            EXPECT_GE(reg.get<p3d::BattleActor>(c.turnOrder[i]).currentTurnOrderAgility,
                      reg.get<p3d::BattleActor>(c.turnOrder[i + 1]).currentTurnOrderAgility);
        }

        for (entt::entity e : c.turnOrder)
        {
            const auto& actor = reg.get<p3d::BattleActor>(e);
            ASSERT_NE(actor.stats, nullptr);
            const ae::q20_12_t baseAg{actor.stats->ag()};
            if (actor.isEnemy())
            {
                EXPECT_EQ(actor.currentTurnOrderAgility, baseAg);
            }
            else
            {
                EXPECT_EQ(actor.currentTurnOrderAgility, baseAg * expectedBoost);
            }
        }
    }

    p3d::endBattle(reg);
    EXPECT_FALSE(p3d::isBattleActive(reg));
}

TEST_F(BattleSystemTest, SkillHpAndSpCostDeductionAndInsufficientResourceGuards)
{
    const char* enemies[] = {"cowardly_maya", "merciless_maya"};
    ASSERT_TRUE(p3d::startBattle(reg, "player", {}, enemies, p3d::BattleStartCondition::PLAYER_ADVANTAGE));

    auto* player = reg.try_get<p3d::BattleActor>(ctx().playerEntity);
    ASSERT_NE(player, nullptr);
    auto* cMaya = findActorByName("Cowardly Maya");
    auto* mMaya = findActorByName("Merciless Maya");
    ASSERT_NE(cMaya, nullptr);
    ASSERT_NE(mMaya, nullptr);
    cMaya->maxHp = 500;
    cMaya->hp = 500;
    mMaya->maxHp = 500;
    mMaya->hp = 500;

    // Orpheus skills: [0] Agi (3 SP, Mag), [1] Bash (10 HP, Phys)
    // 1. Insufficient SP blocks Agi without mutating SP
    player->sp = 2;
    ctx().onSelect(1); // Persona -> CHOOSE_SKILL
    ASSERT_EQ(ctx().phase, p3d::BattlePhase::CHOOSE_SKILL);
    ctx().onSelect(0); // Agi (cost 3 SP)
    EXPECT_EQ(ctx().phase, p3d::BattlePhase::SHOW_ALERT);
    EXPECT_EQ(ctx().alertMessage, "Not enough SP");
    EXPECT_EQ(ctx().alertReturnPhase, p3d::BattlePhase::CHOOSE_SKILL);
    EXPECT_EQ(player->sp, 2);
    ctx().onAlertDismissed();
    ASSERT_EQ(ctx().phase, p3d::BattlePhase::CHOOSE_SKILL);

    // 2. Insufficient HP (hp <= cost) blocks Phys skill Bash to prevent self-KO
    player->hp = 10;
    ctx().onSelect(1); // Bash (cost 10 HP)
    EXPECT_EQ(ctx().phase, p3d::BattlePhase::SHOW_ALERT);
    EXPECT_EQ(ctx().alertMessage, "Not enough HP");
    EXPECT_EQ(ctx().alertReturnPhase, p3d::BattlePhase::CHOOSE_SKILL);
    EXPECT_EQ(player->hp, 10);
    ctx().onAlertDismissed();
    ASSERT_EQ(ctx().phase, p3d::BattlePhase::CHOOSE_SKILL);

    // 3. Sufficient SP deducts Agi cost (3 SP) on target confirmation
    player->sp = 20;
    ctx().onSelect(0); // Agi -> CHOOSE_TARGET
    ASSERT_EQ(ctx().phase, p3d::BattlePhase::CHOOSE_TARGET);
    std::srand(findGuaranteedHitSeed());
    ctx().onSelect(0); // Target first enemy (Cowardly Maya -> Weak to Fire -> One More!)
    EXPECT_EQ(player->sp, 17);
    EXPECT_EQ(ctx().phase, p3d::BattlePhase::SHOW_ALERT);
    ctx().onAlertDismissed();
    ASSERT_EQ(ctx().phase, p3d::BattlePhase::CHOOSE_ACTION); // One More!

    // 4. Sufficient HP deducts Bash cost (10 HP) on target confirmation
    player->hp = 40;
    ctx().onSelect(1); // Persona -> CHOOSE_SKILL
    ASSERT_EQ(ctx().phase, p3d::BattlePhase::CHOOSE_SKILL);
    ctx().onSelect(1); // Bash -> CHOOSE_TARGET
    ASSERT_EQ(ctx().phase, p3d::BattlePhase::CHOOSE_TARGET);
    std::srand(findGuaranteedHitSeed());
    ctx().onSelect(0); // Target first enemy
    EXPECT_EQ(player->hp, 30);

    // 5. MultiAttack (Magaru, 8 SP) deducts SP once even with multiple enemies alive
    const char* party[] = {"yukari"};
    ASSERT_TRUE(p3d::startBattle(reg, "player", party, enemies, p3d::BattleStartCondition::PLAYER_ADVANTAGE));
    // Advance until Yukari's turn
    for (int step = 0; step < 8; ++step)
    {
        auto* cur = reg.try_get<p3d::BattleActor>(ctx().turnOrder[ctx().currentTurnIndex]);
        ASSERT_NE(cur, nullptr);
        if (std::string(cur->name) == "Yukari")
        {
            break;
        }
        ctx().onSelect(2); // Guard
        ctx().onAlertDismissed();
    }
    auto* yukari = reg.try_get<p3d::BattleActor>(ctx().turnOrder[ctx().currentTurnIndex]);
    ASSERT_NE(yukari, nullptr);
    ASSERT_STREQ(yukari->name, "Yukari");
    const std::int32_t yukariSpBefore = yukari->sp;
    // Io skills: [0] Garu, [1] Dia, [2] Magaru (8 SP, MultiAttack)
    ctx().onSelect(1); // Persona -> CHOOSE_SKILL
    ASSERT_EQ(ctx().phase, p3d::BattlePhase::CHOOSE_SKILL);
    std::srand(findGuaranteedHitSeed());
    ctx().onSelect(2); // Magaru resolves immediately across all alive enemies
    EXPECT_EQ(yukari->sp, yukariSpBefore - 8);
    EXPECT_EQ(ctx().phase, p3d::BattlePhase::SHOW_ALERT);
}

TEST_F(BattleSystemTest, AllOutAttackDeclineAvoidsDamageAndDoesNotReofferSameKnockdown)
{
    const char* enemies[] = {"cowardly_maya"};
    ASSERT_TRUE(p3d::startBattle(reg, "player", {}, enemies, p3d::BattleStartCondition::PLAYER_ADVANTAGE));

    auto* maya = findActorByName("Cowardly Maya");
    ASSERT_NE(maya, nullptr);
    maya->maxHp = 500;
    maya->hp = 500;

    // Hit Fire weakness to knock down the sole enemy -> triggers All-Out Attack prompt
    ctx().onSelect(1); // Persona
    ctx().onSelect(0); // Agi
    std::srand(findGuaranteedHitSeed());
    ctx().onSelect(0); // Cowardly Maya
    ASSERT_TRUE(maya->knockedDown);
    ASSERT_EQ(ctx().phase, p3d::BattlePhase::SHOW_ALERT);
    EXPECT_EQ(ctx().alertReturnPhase, p3d::BattlePhase::CONFIRM_ALL_OUT_ATTACK);
    EXPECT_TRUE(ctx().pendingOneMore);

    ctx().onAlertDismissed();
    ASSERT_EQ(ctx().phase, p3d::BattlePhase::CONFIRM_ALL_OUT_ATTACK);

    const std::int32_t hpAfterAgi = maya->hp;
    // Decline All-Out Attack ("No" == index 1)
    ctx().onSelect(1);
    EXPECT_EQ(ctx().phase, p3d::BattlePhase::CHOOSE_ACTION);
    EXPECT_TRUE(ctx().allOutAttackOfferedThisKnockdown);
    EXPECT_FALSE(ctx().pendingOneMore);
    EXPECT_EQ(maya->hp, hpAfterAgi);
    EXPECT_TRUE(maya->knockedDown);

    // Subsequent player action while enemy remains knocked down must NOT re-offer All-Out Attack
    ctx().onSelect(2); // Guard
    EXPECT_EQ(ctx().phase, p3d::BattlePhase::SHOW_ALERT);
    EXPECT_NE(ctx().alertReturnPhase, p3d::BattlePhase::CONFIRM_ALL_OUT_ATTACK);
    EXPECT_TRUE(ctx().advanceAfterAlert);
}

TEST_F(BattleSystemTest, AllOutAttackAcceptPreservesOneMoreWhenEnemiesSurvive)
{
    const char* enemies[] = {"cowardly_maya"};
    ASSERT_TRUE(p3d::startBattle(reg, "player", {}, enemies, p3d::BattleStartCondition::PLAYER_ADVANTAGE));

    auto* maya = findActorByName("Cowardly Maya");
    ASSERT_NE(maya, nullptr);
    maya->maxHp = 500;
    maya->hp = 500;

    // Knock down Cowardly Maya with Agi (grants One More!)
    ctx().onSelect(1); // Persona
    ctx().onSelect(0); // Agi
    std::srand(findGuaranteedHitSeed());
    ctx().onSelect(0); // Cowardly Maya
    ASSERT_EQ(ctx().alertReturnPhase, p3d::BattlePhase::CONFIRM_ALL_OUT_ATTACK);
    ASSERT_TRUE(ctx().pendingOneMore);
    ctx().onAlertDismissed();
    ASSERT_EQ(ctx().phase, p3d::BattlePhase::CONFIRM_ALL_OUT_ATTACK);

    const std::int32_t hpBeforeAoa = maya->hp;
    // Accept All-Out Attack ("Yes" == index 0)
    std::srand(1);
    ctx().onSelect(0);
    EXPECT_LT(maya->hp, hpBeforeAoa);
    EXPECT_GT(maya->hp, 0);
    EXPECT_FALSE(maya->knockedDown);
    EXPECT_TRUE(ctx().allOutAttackOfferedThisKnockdown);
    EXPECT_EQ(ctx().phase, p3d::BattlePhase::SHOW_ALERT);
    EXPECT_FALSE(ctx().advanceAfterAlert);
    EXPECT_FALSE(ctx().endBattleAfterAlert);
    EXPECT_EQ(ctx().alertReturnPhase, p3d::BattlePhase::CHOOSE_ACTION);

    // Dismissing AOA alert preserves One More! on the player's turn
    ctx().onAlertDismissed();
    EXPECT_TRUE(p3d::isBattleActive(reg));
    EXPECT_EQ(ctx().phase, p3d::BattlePhase::CHOOSE_ACTION);
    EXPECT_EQ(ctx().turnOrder[ctx().currentTurnIndex], ctx().playerEntity);
}

TEST_F(BattleSystemTest, AllOutAttackAcceptWinsBattleWhenAllEnemiesDefeated)
{
    const char* party[] = {"junpei", "yukari"};
    const char* enemies[] = {"cowardly_maya"};
    ASSERT_TRUE(p3d::startBattle(reg, "player", party, enemies, p3d::BattleStartCondition::PLAYER_ADVANTAGE));

    auto* maya = findActorByName("Cowardly Maya");
    ASSERT_NE(maya, nullptr);
    // Advance until player's turn if another party member rolled higher/equal agility
    while (ctx().turnOrder[ctx().currentTurnIndex] != ctx().playerEntity)
    {
        ctx().onSelect(2); // Guard
        ctx().onAlertDismissed();
    }

    // Leave enough HP to survive Agi (~25-35 dmg) so AOA triggers and finishes it off
    maya->maxHp = 83;
    maya->hp = 60;

    ctx().onSelect(1); // Persona
    ctx().onSelect(0); // Agi
    std::srand(findGuaranteedHitSeed());
    ctx().onSelect(0); // Cowardly Maya
    ASSERT_GT(maya->hp, 0);
    ASSERT_EQ(ctx().alertReturnPhase, p3d::BattlePhase::CONFIRM_ALL_OUT_ATTACK);
    ctx().onAlertDismissed();
    ASSERT_EQ(ctx().phase, p3d::BattlePhase::CONFIRM_ALL_OUT_ATTACK);

    std::srand(1);
    ctx().onSelect(0); // Yes -> 3-party-member All-Out Attack defeats Cowardly Maya
    EXPECT_EQ(maya->hp, 0);
    EXPECT_TRUE(ctx().endBattleAfterAlert);
    EXPECT_FALSE(ctx().result.playerDied);
    EXPECT_NE(std::string(ctx().alertMessage.c_str()).find("Victory!"), std::string::npos);

    ctx().onAlertDismissed();
    EXPECT_FALSE(p3d::isBattleActive(reg));
    EXPECT_FALSE(ctx().result.playerDied);
}

TEST_F(BattleSystemTest, McDeathTriggersImmediateDefeatEvenWhenPartyMembersAreAlive)
{
    const char* party[] = {"junpei", "yukari"};
    const char* enemies[] = {"cowardly_maya"};
    ASSERT_TRUE(p3d::startBattle(reg, "player", party, enemies, p3d::BattleStartCondition::ENEMY_ADVANTAGE));

    auto* player = reg.try_get<p3d::BattleActor>(ctx().playerEntity);
    auto* junpei = findActorByName("Junpei");
    auto* yukari = findActorByName("Yukari");
    ASSERT_NE(player, nullptr);
    ASSERT_NE(junpei, nullptr);
    ASSERT_NE(yukari, nullptr);

    // MC is at 1 HP while teammates have abundant HP so teammates remain alive when MC falls
    player->hp = 1;
    junpei->maxHp = 999;
    junpei->hp = 999;
    yukari->maxHp = 999;
    yukari->hp = 999;

    std::srand(1);
    bool defeatTriggered = false;
    for (int step = 0; step < 64 && p3d::isBattleActive(reg); ++step)
    {
        if (ctx().phase == p3d::BattlePhase::SHOW_ALERT)
        {
            if (ctx().endBattleAfterAlert)
            {
                defeatTriggered = true;
                break;
            }
            ctx().onAlertDismissed();
        }
        else if (ctx().phase == p3d::BattlePhase::ENEMY_TURN)
        {
            p3d::battleSystem(reg);
        }
        else if (ctx().phase == p3d::BattlePhase::CHOOSE_ACTION)
        {
            ctx().onSelect(2); // Guard
        }
    }

    ASSERT_TRUE(defeatTriggered);
    EXPECT_EQ(player->hp, 0);
    EXPECT_GT(junpei->hp, 0);
    EXPECT_GT(yukari->hp, 0);
    EXPECT_TRUE(ctx().result.playerDied);
    EXPECT_NE(std::string(ctx().alertMessage.c_str()).find("Defeat..."), std::string::npos);

    ctx().onAlertDismissed();
    EXPECT_FALSE(p3d::isBattleActive(reg));
    EXPECT_TRUE(ctx().result.playerDied);
}

TEST_F(BattleSystemTest, SwitchedPersonaThisTurnEnforcesOncePerTurnAfterActionAndResetsNextTurn)
{
    const char* enemies[] = {"merciless_maya"};
    ASSERT_TRUE(p3d::startBattle(reg, "player", {}, enemies, p3d::BattleStartCondition::PLAYER_ADVANTAGE));

    auto* player = reg.try_get<p3d::BattleActor>(ctx().playerEntity);
    auto* maya = findActorByName("Merciless Maya");
    ASSERT_NE(player, nullptr);
    ASSERT_NE(maya, nullptr);
    maya->maxHp = 500;
    maya->hp = 500;

    EXPECT_EQ(player->activePersonaIndex, 0u); // Orpheus
    EXPECT_EQ(ctx().personaBeforeSwitch, 0);
    EXPECT_FALSE(ctx().switchedPersonaThisTurn);

    // Switching before committing an action does NOT lock switching yet
    ctx().onSelect(3); // Switch -> CHOOSE_PERSONA
    ASSERT_EQ(ctx().phase, p3d::BattlePhase::CHOOSE_PERSONA);

    // Selecting already equipped persona shows alert and returns to CHOOSE_PERSONA
    ctx().onSelect(0); // Orpheus (already active)
    EXPECT_EQ(ctx().phase, p3d::BattlePhase::SHOW_ALERT);
    EXPECT_EQ(ctx().alertMessage, "Already using this Persona");
    EXPECT_EQ(ctx().alertReturnPhase, p3d::BattlePhase::CHOOSE_PERSONA);
    ctx().onAlertDismissed();
    ASSERT_EQ(ctx().phase, p3d::BattlePhase::CHOOSE_PERSONA);

    // Switch to Forneus (index 1)
    ctx().onSelect(1);
    EXPECT_EQ(player->activePersonaIndex, 1u);
    EXPECT_EQ(ctx().phase, p3d::BattlePhase::SHOW_ALERT);
    EXPECT_EQ(ctx().alertMessage, "Switched to: Forneus");
    ctx().onAlertDismissed();
    ASSERT_EQ(ctx().phase, p3d::BattlePhase::CHOOSE_ACTION);
    EXPECT_FALSE(ctx().switchedPersonaThisTurn);

    // Can still freely switch back to Orpheus before taking an action, then back to Forneus
    ctx().onSelect(3);
    ctx().onSelect(0);
    ctx().onAlertDismissed();
    EXPECT_EQ(player->activePersonaIndex, 0u);
    EXPECT_FALSE(ctx().switchedPersonaThisTurn);

    ctx().onSelect(3);
    ctx().onSelect(1);
    ctx().onAlertDismissed();
    EXPECT_EQ(player->activePersonaIndex, 1u);
    EXPECT_FALSE(ctx().switchedPersonaThisTurn);

    // Commit an action with Forneus: Bufu (skill index 1) hits Merciless Maya's Ice weakness -> One More!
    ctx().onSelect(1); // Persona -> CHOOSE_SKILL (Forneus: [0] Bash, [1] Bufu)
    ASSERT_EQ(ctx().phase, p3d::BattlePhase::CHOOSE_SKILL);
    ctx().onSelect(1); // Bufu -> CHOOSE_TARGET
    ASSERT_EQ(ctx().phase, p3d::BattlePhase::CHOOSE_TARGET);
    std::srand(findGuaranteedHitSeed());
    ctx().onSelect(0); // Merciless Maya

    // handlePostAction marks switchedPersonaThisTurn = true because activePersonaIndex (1) != personaBeforeSwitch (0)
    EXPECT_TRUE(ctx().switchedPersonaThisTurn);
    ASSERT_EQ(ctx().alertReturnPhase, p3d::BattlePhase::CONFIRM_ALL_OUT_ATTACK);
    ctx().onAlertDismissed();
    ASSERT_EQ(ctx().phase, p3d::BattlePhase::CONFIRM_ALL_OUT_ATTACK);
    ctx().onSelect(1); // Decline AOA -> returns to CHOOSE_ACTION for Player's One More! turn
    ASSERT_EQ(ctx().phase, p3d::BattlePhase::CHOOSE_ACTION);

    // Attempting to switch again during the same turn (One More!) is blocked
    ctx().onSelect(3);
    EXPECT_EQ(ctx().phase, p3d::BattlePhase::SHOW_ALERT);
    EXPECT_EQ(ctx().alertMessage, "Already switched this turn");
    EXPECT_EQ(ctx().alertReturnPhase, p3d::BattlePhase::CHOOSE_ACTION);
    ctx().onAlertDismissed();
    ASSERT_EQ(ctx().phase, p3d::BattlePhase::CHOOSE_ACTION);

    // End player's turn (Guard), process enemy turn, and return to player's next turn
    ctx().onSelect(2); // Guard
    ctx().onAlertDismissed();
    ASSERT_EQ(ctx().phase, p3d::BattlePhase::ENEMY_TURN);

    // Let enemy take its turn (if enemy gets One More, process until player's turn resumes)
    std::srand(1);
    for (int step = 0; step < 8 && ctx().phase != p3d::BattlePhase::CHOOSE_ACTION; ++step)
    {
        if (ctx().phase == p3d::BattlePhase::SHOW_ALERT)
        {
            ctx().onAlertDismissed();
        }
        else if (ctx().phase == p3d::BattlePhase::ENEMY_TURN)
        {
            p3d::battleSystem(reg);
        }
    }

    ASSERT_EQ(ctx().phase, p3d::BattlePhase::CHOOSE_ACTION);
    EXPECT_FALSE(ctx().switchedPersonaThisTurn);
    EXPECT_EQ(ctx().personaBeforeSwitch, 1);

    // Switching back to Orpheus is permitted again on the new turn
    ctx().onSelect(3);
    ASSERT_EQ(ctx().phase, p3d::BattlePhase::CHOOSE_PERSONA);
    ctx().onSelect(0);
    EXPECT_EQ(player->activePersonaIndex, 0u);
    ctx().onAlertDismissed();
    EXPECT_EQ(ctx().phase, p3d::BattlePhase::CHOOSE_ACTION);
}

TEST_F(BattleSystemTest, NonLeaderPartyMemberCannotSwitchPersona)
{
    const char* party[] = {"yukari"};
    const char* enemies[] = {"cowardly_maya"};
    ASSERT_TRUE(p3d::startBattle(reg, "player", party, enemies, p3d::BattleStartCondition::PLAYER_ADVANTAGE));

    for (int step = 0; step < 8; ++step)
    {
        auto* cur = reg.try_get<p3d::BattleActor>(ctx().turnOrder[ctx().currentTurnIndex]);
        ASSERT_NE(cur, nullptr);
        if (std::string(cur->name) == "Yukari")
        {
            break;
        }
        ctx().onSelect(2); // Guard
        ctx().onAlertDismissed();
    }

    auto* yukari = reg.try_get<p3d::BattleActor>(ctx().turnOrder[ctx().currentTurnIndex]);
    ASSERT_NE(yukari, nullptr);
    ASSERT_STREQ(yukari->name, "Yukari");

    ctx().onSelect(3); // Switch
    EXPECT_EQ(ctx().phase, p3d::BattlePhase::SHOW_ALERT);
    EXPECT_EQ(ctx().alertMessage, "Only the leader can switch");
    EXPECT_EQ(ctx().alertReturnPhase, p3d::BattlePhase::CHOOSE_ACTION);
}
