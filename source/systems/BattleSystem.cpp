#include "systems/BattleSystem.hpp"
#include "core/globals.hpp"
#include "core/logger.hpp"
#include "data/BattleDb.hpp"
#include "data/audioDb.hpp"
#include "systems/AudioSystem.hpp"
#include "ui/ui.hpp"

#include <algorithm>
#include <cstdlib>
#include <nds.h>

namespace p3d
{
namespace
{
void updateBattleStatusWidget(entt::registry& registry, BattleContext& ctx, const std::string& msg)
{
    ctx.statusText = msg;
    if (auto* statusW = findUIWidget(registry, "battle_menu", "battle_status"))
    {
        if (auto* tb = etl::get_if<UITextBox>(&statusW->data()))
        {
            tb->text = etl::string_view(ctx.statusText.data(), ctx.statusText.size());
            tb->dirty = true;
        }
    }
}

entt::entity spawnCharacterActor(entt::registry& registry,
                                 const P3D::Battle::BattleDb& db,
                                 const P3D::Battle::CharacterProfileDef& def)
{
    const entt::entity e = registry.create();
    auto& actor = registry.emplace<BattleActor>(e);
    actor.name = def.name() ? def.name()->c_str() : "";
    actor.participantType = def.participant_type();
    actor.maxHp = static_cast<std::int32_t>(def.max_hp());
    actor.hp = actor.maxHp;
    actor.maxSp = static_cast<std::int32_t>(def.max_sp());
    actor.sp = actor.maxSp;
    actor.lv = def.lv();
    actor.charDef = &def;
    actor.activePersonaIndex = 0;

    if (db.weapons() && def.weapon_id())
    {
        actor.weapon = db.weapons()->LookupByKey(def.weapon_id()->c_str());
    }
    if (db.armours() && def.armour_id())
    {
        actor.armour = db.armours()->LookupByKey(def.armour_id()->c_str());
    }
    if (db.shoes() && def.shoe_id())
    {
        actor.shoe = db.shoes()->LookupByKey(def.shoe_id()->c_str());
    }
    if (db.skills() && def.base_attack_skill_id())
    {
        actor.baseAttackAction = db.skills()->LookupByKey(def.base_attack_skill_id()->c_str());
    }
    if (db.personas() && def.persona_ids() && def.persona_ids()->size() > 0)
    {
        if (const auto* pid = def.persona_ids()->Get(0))
        {
            if (const auto* persona = db.personas()->LookupByKey(pid->c_str()))
            {
                actor.stats = persona->stats();
            }
        }
    }
    return e;
}

entt::entity spawnEnemyActor(entt::registry& registry,
                             const P3D::Battle::BattleDb& db,
                             const P3D::Battle::EnemyProfileDef& def)
{
    const entt::entity e = registry.create();
    auto& actor = registry.emplace<BattleActor>(e);
    actor.name = def.name() ? def.name()->c_str() : "";
    actor.participantType = P3D::Battle::ParticipantType_Enemy;
    actor.maxHp = static_cast<std::int32_t>(def.max_hp());
    actor.hp = actor.maxHp;
    actor.maxSp = static_cast<std::int32_t>(def.max_sp());
    actor.sp = actor.maxSp;
    actor.lv = def.lv();
    actor.stats = def.stats();
    actor.enemyDef = &def;

    if (db.armours() && def.armour_id())
    {
        actor.armour = db.armours()->LookupByKey(def.armour_id()->c_str());
    }
    if (db.shoes() && def.shoe_id())
    {
        actor.shoe = db.shoes()->LookupByKey(def.shoe_id()->c_str());
    }
    if (db.skills() && def.base_attack_skill_id())
    {
        actor.baseAttackAction = db.skills()->LookupByKey(def.base_attack_skill_id()->c_str());
    }
    return e;
}

BattleActor* firstAliveEnemy(entt::registry& registry, BattleContext& ctx)
{
    for (entt::entity e : ctx.turnOrder)
    {
        if (auto* a = registry.try_get<BattleActor>(e); a && a->isEnemy() && a->hp > 0)
        {
            return a;
        }
    }
    return nullptr;
}

BattleActor* firstAliveParty(entt::registry& registry, BattleContext& ctx)
{
    for (entt::entity e : ctx.turnOrder)
    {
        if (auto* a = registry.try_get<BattleActor>(e); a && !a->isEnemy() && a->hp > 0)
        {
            return a;
        }
    }
    return nullptr;
}

const P3D::Battle::SkillDef* pickEnemySkill(const P3D::Battle::BattleDb& db, const BattleActor& enemy)
{
    const std::uint32_t skillCount =
        (enemy.enemyDef && enemy.enemyDef->skill_ids()) ? enemy.enemyDef->skill_ids()->size() : 0u;
    const std::uint32_t roll = static_cast<std::uint32_t>(std::rand()) % (skillCount + 1u);
    if (roll == 0 || !db.skills())
    {
        return enemy.baseAttackAction;
    }
    const auto* sid = enemy.enemyDef->skill_ids()->Get(roll - 1u);
    const auto* sk = sid ? db.skills()->LookupByKey(sid->c_str()) : nullptr;
    return sk ? sk : enemy.baseAttackAction;
}

const P3D::Battle::SkillDef* firstActivePersonaSkill(const P3D::Battle::BattleDb& db, const BattleActor& actor)
{
    if (!actor.charDef || !actor.charDef->persona_ids() || !db.personas() || !db.skills() ||
        actor.activePersonaIndex >= actor.charDef->persona_ids()->size())
    {
        return nullptr;
    }
    const auto* pid = actor.charDef->persona_ids()->Get(actor.activePersonaIndex);
    const auto* persona = pid ? db.personas()->LookupByKey(pid->c_str()) : nullptr;
    if (!persona || !persona->skill_ids() || persona->skill_ids()->size() == 0)
    {
        return nullptr;
    }
    const auto* sid = persona->skill_ids()->Get(0);
    return sid ? db.skills()->LookupByKey(sid->c_str()) : nullptr;
}

void advanceTurn(entt::registry& registry, BattleContext& ctx)
{
    if (!firstAliveEnemy(registry, ctx))
    {
        ctx.result.playerDied = false;
        endBattle(registry);
        return;
    }
    if (!firstAliveParty(registry, ctx))
    {
        ctx.result.playerDied = true;
        endBattle(registry);
        return;
    }

    if (ctx.turnOrder.empty())
    {
        endBattle(registry);
        return;
    }

    for (std::size_t tries = 0; tries < ctx.turnOrder.size(); ++tries)
    {
        ctx.currentTurnIndex = (ctx.currentTurnIndex + 1) % ctx.turnOrder.size();
        if (auto* cur = registry.try_get<BattleActor>(ctx.turnOrder[ctx.currentTurnIndex]); cur && cur->hp > 0)
        {
            cur->guarding = false;
            updateBattleStatusWidget(registry,
                                     ctx,
                                     std::string(cur->name) + " HP:" + std::to_string(cur->hp) + "/" +
                                         std::to_string(cur->maxHp));
            return;
        }
    }
}
} // namespace

bool startBattle(entt::registry& registry,
                 const char* playerId,
                 const std::vector<const char*>& partyIds,
                 const std::vector<const char*>& enemyIds,
                 BattleStartCondition condition)
{
    const auto* db = p3d::db::getBattleDb(registry);
    if (!db || !db->characters() || !db->enemies())
    {
        logMessage(LogSeverity::ERROR, "BattleSystem: battle_db.bin not loaded");
        return false;
    }

    endBattle(registry);

    auto& ctx = registry.ctx().contains<BattleContext>() ? registry.ctx().get<BattleContext>()
                                                         : registry.ctx().emplace<BattleContext>();
    ctx.turnOrder.clear();
    ctx.currentTurnIndex = 0;
    ctx.result = BattleResult{};

    const auto* playerDef = db->characters()->LookupByKey(playerId);
    if (!playerDef)
    {
        logMessage(LogSeverity::ERROR, "BattleSystem: missing player profile in battle_db.bin");
        return false;
    }
    ctx.turnOrder.push_back(spawnCharacterActor(registry, *db, *playerDef));

    for (const char* pid : partyIds)
    {
        if (const auto* def = db->characters()->LookupByKey(pid))
        {
            ctx.turnOrder.push_back(spawnCharacterActor(registry, *db, *def));
        }
    }

    bool anyEnemy = false;
    for (const char* eid : enemyIds)
    {
        if (const auto* def = db->enemies()->LookupByKey(eid))
        {
            ctx.turnOrder.push_back(spawnEnemyActor(registry, *db, *def));
            anyEnemy = true;
        }
    }

    if (!anyEnemy)
    {
        endBattle(registry);
        logMessage(LogSeverity::ERROR, "BattleSystem: no enemies resolved from battle_db.bin");
        return false;
    }

    // Apply BattleStartCondition agility boost (matching original BattleSystem turn order)
    for (entt::entity e : ctx.turnOrder)
    {
        auto& a = registry.get<BattleActor>(e);
        const ae::q20_12_t ag{a.stats ? a.stats->ag() : 1};
        if (condition == BattleStartCondition::PlayerAdvantage && !a.isEnemy())
        {
            a.currentTurnOrderAgility = ag * ae::q20_12_t{2};
        }
        else if (condition == BattleStartCondition::EnemyAdvantage && a.isEnemy())
        {
            a.currentTurnOrderAgility = ag * ae::q20_12_t{2};
        }
        else
        {
            a.currentTurnOrderAgility = ag;
        }
    }

    std::sort(ctx.turnOrder.begin(),
              ctx.turnOrder.end(),
              [&](entt::entity a, entt::entity b)
              {
                  return registry.get<BattleActor>(a).currentTurnOrderAgility >
                         registry.get<BattleActor>(b).currentTurnOrderAgility;
              });

    ctx.active = true;
    aegis::audio::stopAudio(registry);
    aegis::audio::registerAudio(registry,
                                getAudioFilepath(AudioType::BATTLE, static_cast<int>(BattleAudio::MASS_DESTRUCTION)),
                                getLoopStart(AudioType::BATTLE, static_cast<int>(BattleAudio::MASS_DESTRUCTION)),
                                getLoopEnd(AudioType::BATTLE, static_cast<int>(BattleAudio::MASS_DESTRUCTION)));
    aegis::audio::playAudio();

    hideUIScreen(registry, "menu_hud");
    showUIScreen(registry, "battle_menu");

    if (auto* listW = findUIWidget(registry, "battle_menu", "battle_list"))
    {
        if (auto* list = etl::get_if<UIList>(&listW->data()))
        {
            list->selectedIndex = 0;
            list->scrollOffset = 0;
            list->active = true;
            list->dirty = true;
        }
    }

    const auto& first = registry.get<BattleActor>(ctx.turnOrder.front());
    updateBattleStatusWidget(
        registry, ctx, std::string(first.name) + " HP:" + std::to_string(first.hp) + "/" + std::to_string(first.maxHp));
    return true;
}

void endBattle(entt::registry& registry)
{
    if (auto* ctx = registry.ctx().find<BattleContext>())
    {
        for (entt::entity e : ctx->turnOrder)
        {
            if (registry.valid(e))
            {
                registry.destroy(e);
            }
        }
        ctx->turnOrder.clear();
        ctx->active = false;
    }
    aegis::audio::stopAudio(registry);
    hideUIScreen(registry, "battle_menu");
    showUIScreen(registry, "menu_hud");
}

bool isBattleActive(const entt::registry& registry)
{
    const auto* ctx = registry.ctx().find<BattleContext>();
    return ctx != nullptr && ctx->active;
}

void battleSystem(entt::registry& registry)
{
    auto* ctx = registry.ctx().find<BattleContext>();
    const auto* db = p3d::db::getBattleDb(registry);
    if (!ctx || !ctx->active || !db || ctx->turnOrder.empty())
    {
        return;
    }

    auto* actor = registry.try_get<BattleActor>(ctx->turnOrder[ctx->currentTurnIndex]);
    if (!actor || actor->hp <= 0)
    {
        advanceTurn(registry, *ctx);
        return;
    }

    if (actor->isEnemy())
    {
        BattleActor* target = firstAliveParty(registry, *ctx);
        const auto* skill = pickEnemySkill(*db, *actor);
        if (target && skill)
        {
            const TurnResult res = resolveEnemyAction(*actor, *target, *skill);
            if (res.oneMore)
            {
                return;
            }
        }
        advanceTurn(registry, *ctx);
        return;
    }

    if ((systemKeysDown & KEY_A) == 0)
    {
        return;
    }

    int selected = 0;
    if (auto* listW = findUIWidget(registry, "battle_menu", "battle_list"))
    {
        if (auto* list = etl::get_if<UIList>(&listW->data()))
        {
            selected = list->selectedIndex;
        }
    }

    BattleActor* enemyTarget = firstAliveEnemy(registry, *ctx);
    TurnResult res{};

    switch (selected)
    {
    case 0: // Attack
        if (enemyTarget)
        {
            res = resolveAttackAction(*actor, *enemyTarget);
        }
        break;
    case 1: // Skill
        if (const auto* sk = firstActivePersonaSkill(*db, *actor))
        {
            res = resolvePersonaAction(*actor, enemyTarget, *sk);
        }
        break;
    case 2: // Switch Persona
        if (actor->participantType == P3D::Battle::ParticipantType_Player)
        {
            resolveSwitchPersona(*actor, *db);
        }
        break;
    case 3: // Guard
        res = resolveGuardAction(*actor);
        break;
    case 4: // Escape
        ctx->result.playerDied = false;
        endBattle(registry);
        return;
    default:
        break;
    }

    if (!res.oneMore)
    {
        advanceTurn(registry, *ctx);
    }
}

} // namespace p3d
