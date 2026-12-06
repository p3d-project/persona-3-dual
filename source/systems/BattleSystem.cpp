/**
 * @file    BattleSystem.cpp
 * @brief   Implements turn-based combat flow, enemy AI, and battle_menu UI state.
 * @author  Taha Rashid (TheBossT910 / thebosst)
 */

#include "systems/BattleSystem.hpp"
#include "core/globals.hpp"
#include "core/logger.hpp"
#include "data/BattleDb.hpp"
#include "data/audioDb.hpp"
#include "scene.hpp"
#include "systems/AudioSystem.hpp"
#include "ui/ui.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <nds.h>

namespace p3d
{
namespace
{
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

BattleActor* firstAliveEnemy(entt::registry& registry, const BattleContext& ctx)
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

BattleActor* firstAliveParty(entt::registry& registry, const BattleContext& ctx)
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

bool canTriggerAllOutAttack(entt::registry& registry, const BattleContext& ctx)
{
    int aliveEnemies = 0;
    int knockedEnemies = 0;
    int readyParty = 0;
    for (entt::entity e : ctx.turnOrder)
    {
        const auto* a = registry.try_get<BattleActor>(e);
        if (!a || a->hp <= 0)
        {
            continue;
        }
        if (a->isEnemy())
        {
            ++aliveEnemies;
            if (a->knockedDown)
            {
                ++knockedEnemies;
            }
        }
        else if (a->canParticipateInAllOutAttack())
        {
            ++readyParty;
        }
    }
    return aliveEnemies > 0 && knockedEnemies == aliveEnemies && readyParty >= 2;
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

const P3D::Battle::PersonaDef* getActivePersona(const P3D::Battle::BattleDb& db, const BattleActor& actor)
{
    if (!actor.charDef || !actor.charDef->persona_ids() || !db.personas() ||
        actor.activePersonaIndex >= actor.charDef->persona_ids()->size())
    {
        return nullptr;
    }
    const auto* pid = actor.charDef->persona_ids()->Get(actor.activePersonaIndex);
    return pid ? db.personas()->LookupByKey(pid->c_str()) : nullptr;
}

void pushListToWidget(entt::registry& registry, BattleContext& ctx, etl::string_view header)
{
    ctx.headerText.assign(header.data(), std::min<std::size_t>(header.size(), ctx.headerText.max_size()));
    auto* listW = findUIWidget(registry, "battle_menu", "battle_list");
    if (!listW)
    {
        return;
    }
    auto* list = etl::get_if<UIList>(&listW->data());
    if (!list)
    {
        return;
    }

    list->headerText = etl::string_view(ctx.headerText.data(), ctx.headerText.size());
    list->blinkHeader = true;
    list->items.clear();
    for (const auto& lbl : ctx.optionLabels)
    {
        if (!list->items.full())
        {
            list->items.push_back(etl::string_view(lbl.data(), lbl.size()));
        }
    }
    list->selectedIndex = 0;
    list->scrollOffset = 0;
    list->active = true;
    list->dirty = true;
}

void pushOptionLabel(BattleContext& ctx, const char* text)
{
    if (ctx.optionLabels.full() || text == nullptr)
    {
        return;
    }
    etl::string<32> entry;
    const std::size_t len = std::strlen(text);
    entry.assign(text, std::min<std::size_t>(len, entry.max_size()));
    ctx.optionLabels.push_back(entry);
}

void enterChooseAction(entt::registry& registry, BattleContext& ctx);

void showBattleAlert(entt::registry& registry,
                     BattleContext& ctx,
                     const std::string& msg,
                     BattlePhase returnPhase,
                     bool advanceAfter = false,
                     bool endAfter = false)
{
    ctx.phase = BattlePhase::SHOW_ALERT;
    ctx.alertReturnPhase = returnPhase;
    ctx.advanceAfterAlert = advanceAfter;
    ctx.endBattleAfterAlert = endAfter;
    ctx.alertMessage = msg;
    if (auto* listW = findUIWidget(registry, "battle_menu", "battle_list"))
    {
        if (auto* list = etl::get_if<UIList>(&listW->data()))
        {
            list->headerText = etl::string_view();
            list->blinkHeader = false;
            showUIListAlert(*list, etl::string_view(ctx.alertMessage.data(), ctx.alertMessage.size()), 120);
        }
    }
}

void appendTurnResultText(std::string& out, const char* actorName, const TurnResult& res, const BattleActor* target)
{
    if (actorName && actorName[0] != '\0')
    {
        out += actorName;
        if (!res.actionName.empty())
        {
            out += ": ";
            out += res.actionName;
        }
        out += "\n";
    }
    else if (!res.actionName.empty())
    {
        out += res.actionName;
        out += "\n";
    }

    if (res.hit && target && res.hpDelta != 0)
    {
        if (res.hpDelta < 0)
        {
            out += "Damage: " + std::to_string(-res.hpDelta) + "\n";
        }
        else
        {
            out += "HP healed: " + std::to_string(res.hpDelta) + "\n";
        }
        out += std::string(target->name) + " HP: " + std::to_string(target->hp) + "/" + std::to_string(target->maxHp) +
               "\n";
    }
    else if (!res.hit && target)
    {
        out += "Missed!\n";
    }

    if (res.oneMore)
    {
        out += "One More!\n";
    }
}

void enterChooseAction(entt::registry& registry, BattleContext& ctx)
{
    if (ctx.turnOrder.empty())
    {
        endBattle(registry);
        return;
    }
    const auto* actor = registry.try_get<BattleActor>(ctx.turnOrder[ctx.currentTurnIndex]);
    if (!actor)
    {
        return;
    }

    ctx.phase = BattlePhase::CHOOSE_ACTION;
    ctx.pendingAction = -1;
    ctx.pendingSkill = nullptr;
    ctx.optionLabels.clear();
    ctx.optionLabels.push_back("Attack");
    ctx.optionLabels.push_back("Persona");
    ctx.optionLabels.push_back("Guard");
    ctx.optionLabels.push_back("Switch");

    pushListToWidget(registry, ctx, actor->name);
}

void enterChooseSkill(entt::registry& registry, BattleContext& ctx)
{
    const auto* db = p3d::db::getBattleDb(registry);
    const auto* actor = registry.try_get<BattleActor>(ctx.turnOrder[ctx.currentTurnIndex]);
    if (!db || !actor)
    {
        enterChooseAction(registry, ctx);
        return;
    }

    const auto* persona = getActivePersona(*db, *actor);
    ctx.skillOptions.clear();
    ctx.optionLabels.clear();

    if (persona && persona->skill_ids() && db->skills())
    {
        for (flatbuffers::uoffset_t i = 0; i < persona->skill_ids()->size(); ++i)
        {
            const auto* sid = persona->skill_ids()->Get(i);
            const auto* sk = sid ? db->skills()->LookupByKey(sid->c_str()) : nullptr;
            if (sk && !ctx.skillOptions.full())
            {
                ctx.skillOptions.push_back(sk);
                pushOptionLabel(ctx, sk->name() ? sk->name()->c_str() : "Skill");
            }
        }
    }

    if (ctx.skillOptions.empty())
    {
        showBattleAlert(registry, ctx, "No skills available", BattlePhase::CHOOSE_ACTION);
        return;
    }

    ctx.phase = BattlePhase::CHOOSE_SKILL;
    pushListToWidget(registry, ctx, "Skills");
}

void enterChoosePersona(entt::registry& registry, BattleContext& ctx)
{
    const auto* db = p3d::db::getBattleDb(registry);
    const auto* actor = registry.try_get<BattleActor>(ctx.turnOrder[ctx.currentTurnIndex]);
    if (!db || !actor || !actor->charDef || !actor->charDef->persona_ids() || !db->personas())
    {
        showBattleAlert(registry, ctx, "Cannot switch Persona", BattlePhase::CHOOSE_ACTION);
        return;
    }

    ctx.personaIndices.clear();
    ctx.optionLabels.clear();
    for (flatbuffers::uoffset_t i = 0; i < actor->charDef->persona_ids()->size(); ++i)
    {
        const auto* pid = actor->charDef->persona_ids()->Get(i);
        const auto* p = pid ? db->personas()->LookupByKey(pid->c_str()) : nullptr;
        if (p && !ctx.personaIndices.full())
        {
            ctx.personaIndices.push_back(static_cast<uint8_t>(i));
            pushOptionLabel(ctx, p->name() ? p->name()->c_str() : "Persona");
        }
    }

    if (ctx.personaIndices.empty())
    {
        showBattleAlert(registry, ctx, "No Personas available", BattlePhase::CHOOSE_ACTION);
        return;
    }

    ctx.phase = BattlePhase::CHOOSE_PERSONA;
    pushListToWidget(registry, ctx, "Persona");
}

void enterChooseTarget(entt::registry& registry, BattleContext& ctx, bool healTarget)
{
    ctx.targetHeal = healTarget;
    ctx.targetEntities.clear();
    ctx.optionLabels.clear();

    for (entt::entity e : ctx.turnOrder)
    {
        const auto* a = registry.try_get<BattleActor>(e);
        if (!a || a->hp <= 0)
        {
            continue;
        }
        if ((healTarget ? !a->isEnemy() : a->isEnemy()) && !ctx.targetEntities.full())
        {
            ctx.targetEntities.push_back(e);
            pushOptionLabel(ctx, a->name);
        }
    }

    if (ctx.targetEntities.empty())
    {
        enterChooseAction(registry, ctx);
        return;
    }

    ctx.phase = BattlePhase::CHOOSE_TARGET;
    pushListToWidget(registry, ctx, "Target");
}

void enterConfirmAllOutAttack(entt::registry& registry, BattleContext& ctx)
{
    ctx.phase = BattlePhase::CONFIRM_ALL_OUT_ATTACK;
    ctx.optionLabels.clear();
    ctx.optionLabels.push_back("Yes");
    ctx.optionLabels.push_back("No");
    pushListToWidget(registry, ctx, "Confirm All-out-attack?");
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
            cur->knockedDown = false;
            if (cur->isEnemy())
            {
                ctx.phase = BattlePhase::ENEMY_TURN;
            }
            else
            {
                enterChooseAction(registry, ctx);
            }
            return;
        }
    }
}

void handlePostAction(
    entt::registry& registry, BattleContext& ctx, const std::string& summary, bool oneMore, bool isEnemyAction)
{
    std::string msg = summary;
    if (!firstAliveEnemy(registry, ctx))
    {
        msg += "Victory!";
        ctx.result.playerDied = false;
        showBattleAlert(registry, ctx, msg, BattlePhase::INACTIVE, false, true);
        return;
    }
    if (!firstAliveParty(registry, ctx))
    {
        msg += "Defeat...";
        ctx.result.playerDied = true;
        showBattleAlert(registry, ctx, msg, BattlePhase::INACTIVE, false, true);
        return;
    }

    if (!isEnemyAction && canTriggerAllOutAttack(registry, ctx))
    {
        showBattleAlert(registry, ctx, msg, BattlePhase::CONFIRM_ALL_OUT_ATTACK, false, false);
        return;
    }

    if (oneMore)
    {
        showBattleAlert(
            registry, ctx, msg, isEnemyAction ? BattlePhase::ENEMY_TURN : BattlePhase::CHOOSE_ACTION, false, false);
    }
    else
    {
        showBattleAlert(registry, ctx, msg, BattlePhase::CHOOSE_ACTION, true, false);
    }
}

struct BattleMenuCallbacks
{
    BattleContext* ctx = nullptr;

    void onSelect(int selected)
    {
        if (!ctx || !ctx->reg || !ctx->active || ctx->turnOrder.empty())
        {
            return;
        }
        entt::registry& registry = *ctx->reg;
        auto* actor = registry.try_get<BattleActor>(ctx->turnOrder[ctx->currentTurnIndex]);
        if (!actor)
        {
            return;
        }

        switch (ctx->phase)
        {
        case BattlePhase::CHOOSE_ACTION:
            switch (selected)
            {
            case 0: // Attack
                ctx->pendingAction = 0;
                ctx->pendingSkill = nullptr;
                enterChooseTarget(registry, *ctx, false);
                break;
            case 1: // Persona (Skills)
                ctx->pendingAction = 1;
                enterChooseSkill(registry, *ctx);
                break;
            case 2: // Guard
            {
                const TurnResult res = resolveGuardAction(*actor);
                std::string summary = std::string(actor->name) + " is guarding.\n";
                handlePostAction(registry, *ctx, summary, res.oneMore, false);
                break;
            }
            case 3: // Switch Persona
                if (actor->participantType == P3D::Battle::ParticipantType_Player)
                {
                    enterChoosePersona(registry, *ctx);
                }
                else
                {
                    showBattleAlert(registry, *ctx, "Only the leader can switch", BattlePhase::CHOOSE_ACTION);
                }
                break;
            default:
                break;
            }
            break;

        case BattlePhase::CHOOSE_SKILL:
        {
            if (selected < 0 || static_cast<std::size_t>(selected) >= ctx->skillOptions.size())
            {
                return;
            }
            const auto* sk = ctx->skillOptions[selected];
            const std::int32_t cost = sk->cost();
            if (sk->skill_race() == P3D::Battle::SkillRace_Phys)
            {
                if (actor->hp <= cost)
                {
                    showBattleAlert(registry, *ctx, "Not enough HP", BattlePhase::CHOOSE_SKILL);
                    return;
                }
            }
            else
            {
                if (actor->sp < cost)
                {
                    showBattleAlert(registry, *ctx, "Not enough SP", BattlePhase::CHOOSE_SKILL);
                    return;
                }
            }

            ctx->pendingSkill = sk;
            const auto st = sk->skill_type();
            if (st == P3D::Battle::SkillType_MultiAttack || st == P3D::Battle::SkillType_MultiHeal)
            {
                bool anyOneMore = false;
                std::string summary;
                const bool healMulti = (st == P3D::Battle::SkillType_MultiHeal);
                for (entt::entity e : ctx->turnOrder)
                {
                    auto* tgt = registry.try_get<BattleActor>(e);
                    if (!tgt || tgt->hp <= 0)
                    {
                        continue;
                    }
                    if (healMulti ? !tgt->isEnemy() : tgt->isEnemy())
                    {
                        const TurnResult r = resolvePersonaAction(*actor, tgt, *sk);
                        appendTurnResultText(summary, actor->name, r, tgt);
                        if (r.oneMore)
                        {
                            anyOneMore = true;
                        }
                    }
                }
                handlePostAction(registry, *ctx, summary, anyOneMore, false);
            }
            else
            {
                const bool healTarget = (sk->skill_target() == P3D::Battle::SkillTarget_OwnTeam ||
                                         sk->skill_target() == P3D::Battle::SkillTarget_Self);
                enterChooseTarget(registry, *ctx, healTarget);
            }
            break;
        }

        case BattlePhase::CHOOSE_PERSONA:
        {
            if (selected < 0 || static_cast<std::size_t>(selected) >= ctx->personaIndices.size())
            {
                return;
            }
            const std::uint8_t chosenIdx = ctx->personaIndices[selected];
            if (chosenIdx == actor->activePersonaIndex)
            {
                showBattleAlert(registry, *ctx, "Already using this Persona", BattlePhase::CHOOSE_PERSONA);
                return;
            }
            actor->activePersonaIndex = chosenIdx;
            const auto* db = p3d::db::getBattleDb(registry);
            std::string pName = "Persona";
            if (db)
            {
                if (const auto* persona = getActivePersona(*db, *actor))
                {
                    actor->stats = persona->stats();
                    if (persona->name())
                    {
                        pName = persona->name()->str();
                    }
                }
            }
            showBattleAlert(registry, *ctx, "Switched to: " + pName, BattlePhase::CHOOSE_ACTION);
            break;
        }

        case BattlePhase::CHOOSE_TARGET:
        {
            if (selected < 0 || static_cast<std::size_t>(selected) >= ctx->targetEntities.size())
            {
                return;
            }
            auto* tgt = registry.try_get<BattleActor>(ctx->targetEntities[selected]);
            if (!tgt)
            {
                enterChooseAction(registry, *ctx);
                return;
            }
            TurnResult res{};
            if (ctx->pendingAction == 0)
            {
                res = resolveAttackAction(*actor, *tgt);
            }
            else if (ctx->pendingSkill)
            {
                res = resolvePersonaAction(*actor, tgt, *ctx->pendingSkill);
            }
            std::string summary;
            appendTurnResultText(summary, actor->name, res, tgt);
            handlePostAction(registry, *ctx, summary, res.oneMore, false);
            break;
        }

        case BattlePhase::CONFIRM_ALL_OUT_ATTACK:
            if (selected == 0) // Yes
            {
                std::uint32_t participants = 0;
                for (entt::entity e : ctx->turnOrder)
                {
                    if (const auto* a = registry.try_get<BattleActor>(e); a && a->canParticipateInAllOutAttack())
                    {
                        ++participants;
                    }
                }
                std::string summary = "All-Out Attack!\n";
                for (entt::entity e : ctx->turnOrder)
                {
                    if (auto* enemy = registry.try_get<BattleActor>(e); enemy && enemy->isEnemy() && enemy->hp > 0)
                    {
                        const std::uint32_t dmg = BattleCalcs::allOutAttack(*actor, *enemy, participants, nullptr);
                        enemy->hp = std::max<std::int32_t>(0, enemy->hp - static_cast<std::int32_t>(dmg));
                        enemy->knockedDown = false;
                        summary += std::string(enemy->name) + ": -" + std::to_string(dmg) + " HP (" +
                                   std::to_string(enemy->hp) + ")\n";
                    }
                }
                handlePostAction(registry, *ctx, summary, false, false);
            }
            else // No
            {
                advanceTurn(registry, *ctx);
            }
            break;

        default:
            break;
        }
    }

    void onCancel()
    {
        if (!ctx || !ctx->reg || !ctx->active)
        {
            return;
        }
        entt::registry& registry = *ctx->reg;
        switch (ctx->phase)
        {
        case BattlePhase::CHOOSE_SKILL:
        case BattlePhase::CHOOSE_PERSONA:
            enterChooseAction(registry, *ctx);
            break;
        case BattlePhase::CHOOSE_TARGET:
            if (ctx->pendingAction == 1)
            {
                enterChooseSkill(registry, *ctx);
            }
            else
            {
                enterChooseAction(registry, *ctx);
            }
            break;
        case BattlePhase::CONFIRM_ALL_OUT_ATTACK:
            advanceTurn(registry, *ctx);
            break;
        case BattlePhase::CHOOSE_ACTION:
        default:
            // Root battle menu ignores cancel (matching original BattleMenu::prevOption)
            break;
        }
    }

    void onAlertDismissed()
    {
        if (!ctx || !ctx->reg || !ctx->active)
        {
            return;
        }
        entt::registry& registry = *ctx->reg;
        if (ctx->endBattleAfterAlert)
        {
            ctx->endBattleAfterAlert = false;
            endBattle(registry);
            return;
        }
        if (ctx->advanceAfterAlert)
        {
            ctx->advanceAfterAlert = false;
            advanceTurn(registry, *ctx);
            return;
        }
        switch (ctx->alertReturnPhase)
        {
        case BattlePhase::CHOOSE_SKILL:
            enterChooseSkill(registry, *ctx);
            break;
        case BattlePhase::CHOOSE_PERSONA:
            enterChoosePersona(registry, *ctx);
            break;
        case BattlePhase::CHOOSE_TARGET:
            enterChooseTarget(registry, *ctx, ctx->targetHeal);
            break;
        case BattlePhase::CONFIRM_ALL_OUT_ATTACK:
            enterConfirmAllOutAttack(registry, *ctx);
            break;
        case BattlePhase::ENEMY_TURN:
            ctx->phase = BattlePhase::ENEMY_TURN;
            break;
        case BattlePhase::CHOOSE_ACTION:
        default:
            enterChooseAction(registry, *ctx);
            break;
        }
    }
};

BattleMenuCallbacks sBattleCallbacks;

void restoreSceneMusic(entt::registry& registry)
{
    const auto* sceneDef = getActiveSceneDef(registry);
    if (!sceneDef || !sceneDef->music() || !sceneDef->music()->filename())
    {
        return;
    }
    const auto* music = sceneDef->music();
    aegis::audio::registerAudio(registry,
                                aegis::io::getBasePath() + "music/" + music->filename()->str() + ".qoa",
                                ae::q20_12_t::from_raw_value(music->loop_start_time()),
                                ae::q20_12_t::from_raw_value(music->loop_end_time()));
    aegis::audio::playAudio();
}
} // namespace

bool startBattle(entt::registry& registry,
                 const char* playerId,
                 etl::span<const char* const> partyIds,
                 etl::span<const char* const> enemyIds,
                 BattleStartCondition condition)
{
    const auto* db = p3d::db::getBattleDb(registry);
    if (!db || !db->characters() || !db->enemies())
    {
        logMessage(LogSeverity::ERROR, "BattleSystem: battle_db.bin not loaded");
        return false;
    }

    if (isBattleActive(registry))
    {
        endBattle(registry);
    }

    auto& ctx = registry.ctx().contains<BattleContext>() ? registry.ctx().get<BattleContext>()
                                                         : registry.ctx().emplace<BattleContext>();
    ctx.reg = &registry;
    ctx.turnOrder.clear();
    ctx.currentTurnIndex = 0;
    ctx.result = BattleResult{};
    ctx.phase = BattlePhase::INACTIVE;
    ctx.pendingAction = -1;
    ctx.pendingSkill = nullptr;
    ctx.advanceAfterAlert = false;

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

    for (entt::entity e : ctx.turnOrder)
    {
        auto& a = registry.get<BattleActor>(e);
        const ae::q20_12_t ag{a.stats ? a.stats->ag() : 1};
        if (condition == BattleStartCondition::PLAYER_ADVANTAGE && !a.isEnemy())
        {
            a.currentTurnOrderAgility = ag * ae::q20_12_t{2};
        }
        else if (condition == BattleStartCondition::ENEMY_ADVANTAGE && a.isEnemy())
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
    sBattleCallbacks.ctx = &ctx;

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
            list->onSelect =
                etl::delegate<void(int)>::create<BattleMenuCallbacks, &BattleMenuCallbacks::onSelect>(sBattleCallbacks);
            list->onCancel =
                etl::delegate<void()>::create<BattleMenuCallbacks, &BattleMenuCallbacks::onCancel>(sBattleCallbacks);
            list->onAlertDismissed =
                etl::delegate<void()>::create<BattleMenuCallbacks, &BattleMenuCallbacks::onAlertDismissed>(
                    sBattleCallbacks);
        }
    }

    const auto& first = registry.get<BattleActor>(ctx.turnOrder.front());
    if (first.isEnemy())
    {
        ctx.phase = BattlePhase::ENEMY_TURN;
    }
    else
    {
        enterChooseAction(registry, ctx);
    }
    return true;
}

void endBattle(entt::registry& registry)
{
    bool wasActive = false;
    if (auto* ctx = registry.ctx().find<BattleContext>())
    {
        wasActive = ctx->active;
        for (entt::entity e : ctx->turnOrder)
        {
            if (registry.valid(e))
            {
                registry.destroy(e);
            }
        }
        ctx->turnOrder.clear();
        ctx->active = false;
        ctx->phase = BattlePhase::INACTIVE;
    }
    aegis::audio::stopAudio(registry);
    hideUIScreen(registry, "battle_menu");
    showUIScreen(registry, "menu_hud");
    if (wasActive)
    {
        restoreSceneMusic(registry);
    }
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

    if (ctx->phase == BattlePhase::SHOW_ALERT)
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
            std::string summary;
            appendTurnResultText(summary, actor->name, res, target);
            handlePostAction(registry, *ctx, summary, res.oneMore, true);
        }
        else
        {
            advanceTurn(registry, *ctx);
        }
        return;
    }

    if (ctx->phase == BattlePhase::INACTIVE)
    {
        enterChooseAction(registry, *ctx);
    }
}

} // namespace p3d
