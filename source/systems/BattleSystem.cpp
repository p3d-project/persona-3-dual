/**
 * @file    BattleSystem.cpp
 * @brief   Implements turn-based combat flow, enemy AI, and battle_menu UI state.
 * @author  Nolan Kolb (TrueGiles / themoonwalker8692)
 */

#include "systems/BattleSystem.hpp"
#include "Scene.hpp"
#include "core/Logger.hpp"
#include "data/AudioDb.hpp"
#include "data/BattleDb.hpp"
#include "systems/AudioSystem.hpp"
#include "ui/UI.hpp"
#include "utils/IOUtils.hpp"
#include "utils/MathUtils.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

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

void destroyBattleEntities(entt::registry& registry, BattleContext& ctx)
{
    for (entt::entity e : ctx.turnOrder)
    {
        if (registry.valid(e))
        {
            registry.destroy(e);
        }
    }
    ctx.turnOrder.clear();
    ctx.playerEntity = entt::null;
}

const BattleActor* firstAliveEnemy(const entt::registry& registry, const BattleContext& ctx)
{
    for (entt::entity e : ctx.turnOrder)
    {
        if (const auto* a = registry.try_get<BattleActor>(e); a && a->isEnemy() && a->hp > 0)
        {
            return a;
        }
    }
    return nullptr;
}

const BattleActor* firstAliveParty(const entt::registry& registry, const BattleContext& ctx)
{
    for (entt::entity e : ctx.turnOrder)
    {
        if (const auto* a = registry.try_get<BattleActor>(e); a && !a->isEnemy() && a->hp > 0)
        {
            return a;
        }
    }
    return nullptr;
}

BattleActor* pickRandomAliveParty(entt::registry& registry, const BattleContext& ctx)
{
    etl::vector<BattleActor*, MAX_BATTLE_PARTICIPANTS> alive;
    for (entt::entity e : ctx.turnOrder)
    {
        if (auto* a = registry.try_get<BattleActor>(e); a && !a->isEnemy() && a->hp > 0 && !alive.full())
        {
            alive.push_back(a);
        }
    }
    if (alive.empty())
    {
        return nullptr;
    }
    return alive[static_cast<std::size_t>(std::rand()) % alive.size()];
}

bool isPlayerDefeated(const entt::registry& registry, const BattleContext& ctx)
{
    if (ctx.playerEntity != entt::null && registry.valid(ctx.playerEntity))
    {
        const auto* playerActor = registry.try_get<BattleActor>(ctx.playerEntity);
        if (!playerActor || playerActor->hp <= 0)
        {
            return true;
        }
    }
    return !firstAliveParty(registry, ctx);
}

bool anyAlivePartyNeedsHeal(const entt::registry& registry, const BattleContext& ctx)
{
    for (entt::entity e : ctx.turnOrder)
    {
        if (const auto* a = registry.try_get<BattleActor>(e); a && !a->isEnemy() && a->hp > 0 && a->hp < a->maxHp)
        {
            return true;
        }
    }
    return false;
}

void deductSkillCost(BattleActor& actor, const P3D::Battle::SkillDef& skill)
{
    const std::int32_t cost = skill.cost();
    if (skill.skill_race() == P3D::Battle::SkillRace_Phys)
    {
        actor.hp = std::max<std::int32_t>(1, actor.hp - cost);
    }
    else
    {
        actor.sp = std::max<std::int32_t>(0, actor.sp - cost);
    }
}

void appendBounded(etl::string<128>& out, const char* text)
{
    if (!text)
    {
        return;
    }
    const std::size_t avail = out.max_size() - out.size();
    if (avail == 0)
    {
        return;
    }
    out.append(text, std::min<std::size_t>(std::strlen(text), avail));
}

bool canTriggerAllOutAttack(const entt::registry& registry, const BattleContext& ctx)
{
    int aliveEnemies = 0;
    int knockedEnemies = 0;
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
    }
    return aliveEnemies > 0 && knockedEnemies == aliveEnemies;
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
                     etl::string_view msg,
                     BattlePhase returnPhase,
                     bool advanceAfter = false,
                     bool endAfter = false)
{
    ctx.phase = BattlePhase::SHOW_ALERT;
    ctx.alertReturnPhase = returnPhase;
    ctx.advanceAfterAlert = advanceAfter;
    ctx.endBattleAfterAlert = endAfter;
    ctx.alertMessage.assign(msg.data(), std::min<std::size_t>(msg.size(), ctx.alertMessage.max_size()));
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

void appendTurnResultText(etl::string<128>& out,
                          const char* actorName,
                          const TurnResult& res,
                          const BattleActor* target)
{
    char line[64];
    if (actorName && actorName[0] != '\0')
    {
        if (!res.actionName.empty())
        {
            std::snprintf(line, sizeof(line), "%s: %s\n", actorName, res.actionName.c_str());
        }
        else
        {
            std::snprintf(line, sizeof(line), "%s\n", actorName);
        }
        appendBounded(out, line);
    }
    else if (!res.actionName.empty())
    {
        std::snprintf(line, sizeof(line), "%s\n", res.actionName.c_str());
        appendBounded(out, line);
    }

    if (res.hit && target && res.hpDelta != 0)
    {
        if (res.hpDelta < 0)
        {
            std::snprintf(line, sizeof(line), "Damage: %d\n", static_cast<int>(-res.hpDelta));
        }
        else
        {
            std::snprintf(line, sizeof(line), "HP healed: %d\n", static_cast<int>(res.hpDelta));
        }
        appendBounded(out, line);

        std::snprintf(line,
                      sizeof(line),
                      "%s HP: %d/%d\n",
                      target->name,
                      static_cast<int>(target->hp),
                      static_cast<int>(target->maxHp));
        appendBounded(out, line);
    }
    else if (!res.hit && target)
    {
        appendBounded(out, "Missed!\n");
    }

    if (res.oneMore)
    {
        appendBounded(out, "One More!\n");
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
    if (isPlayerDefeated(registry, ctx))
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
            ctx.pendingOneMore = false;
            ctx.switchedPersonaThisTurn = false;
            ctx.personaBeforeSwitch = cur->isEnemy() ? -1 : static_cast<int>(cur->activePersonaIndex);
            if (cur->isEnemy())
            {
                ctx.allOutAttackOfferedThisKnockdown = false;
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
    entt::registry& registry, BattleContext& ctx, const etl::string<128>& summary, bool oneMore, bool isEnemyAction)
{
    if (!isEnemyAction && !ctx.turnOrder.empty())
    {
        if (const auto* act = registry.try_get<BattleActor>(ctx.turnOrder[ctx.currentTurnIndex]);
            act && !act->isEnemy() && ctx.personaBeforeSwitch >= 0 &&
            static_cast<int>(act->activePersonaIndex) != ctx.personaBeforeSwitch)
        {
            ctx.switchedPersonaThisTurn = true;
        }
    }

    etl::string<128> msg = summary;
    if (!firstAliveEnemy(registry, ctx))
    {
        appendBounded(msg, "Victory!");
        ctx.result.playerDied = false;
        showBattleAlert(registry, ctx, etl::string_view(msg.data(), msg.size()), BattlePhase::INACTIVE, false, true);
        return;
    }
    if (isPlayerDefeated(registry, ctx))
    {
        appendBounded(msg, "Defeat...");
        ctx.result.playerDied = true;
        showBattleAlert(registry, ctx, etl::string_view(msg.data(), msg.size()), BattlePhase::INACTIVE, false, true);
        return;
    }

    if (!isEnemyAction && !ctx.allOutAttackOfferedThisKnockdown && canTriggerAllOutAttack(registry, ctx))
    {
        ctx.pendingOneMore = oneMore;
        showBattleAlert(
            registry, ctx, etl::string_view(msg.data(), msg.size()), BattlePhase::CONFIRM_ALL_OUT_ATTACK, false, false);
        return;
    }

    if (oneMore)
    {
        showBattleAlert(registry,
                        ctx,
                        etl::string_view(msg.data(), msg.size()),
                        isEnemyAction ? BattlePhase::ENEMY_TURN : BattlePhase::CHOOSE_ACTION,
                        false,
                        false);
    }
    else
    {
        showBattleAlert(
            registry, ctx, etl::string_view(msg.data(), msg.size()), BattlePhase::CHOOSE_ACTION, true, false);
    }
}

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

void BattleContext::onSelect(int selected)
{
    if (!reg || !active || turnOrder.empty())
    {
        return;
    }
    entt::registry& registry = *reg;
    auto* actor = registry.try_get<BattleActor>(turnOrder[currentTurnIndex]);
    if (!actor)
    {
        return;
    }

    switch (phase)
    {
    case BattlePhase::CHOOSE_ACTION:
        switch (selected)
        {
        case 0: // Attack
            pendingAction = 0;
            pendingSkill = nullptr;
            enterChooseTarget(registry, *this, false);
            break;
        case 1: // Persona (Skills)
            pendingAction = 1;
            enterChooseSkill(registry, *this);
            break;
        case 2: // Guard
        {
            const TurnResult res = resolveGuardAction(*actor);
            etl::string<128> summary;
            char line[64];
            std::snprintf(line, sizeof(line), "%s is guarding.\n", actor->name);
            appendBounded(summary, line);
            handlePostAction(registry, *this, summary, res.oneMore, false);
            break;
        }
        case 3: // Switch Persona
            if (actor->participantType != P3D::Battle::ParticipantType_Player)
            {
                showBattleAlert(registry, *this, "Only the leader can switch", BattlePhase::CHOOSE_ACTION);
            }
            else if (switchedPersonaThisTurn)
            {
                showBattleAlert(registry, *this, "Already switched this turn", BattlePhase::CHOOSE_ACTION);
            }
            else
            {
                enterChoosePersona(registry, *this);
            }
            break;
        default:
            break;
        }
        break;

    case BattlePhase::CHOOSE_SKILL:
    {
        if (selected < 0 || static_cast<std::size_t>(selected) >= skillOptions.size())
        {
            return;
        }
        const auto* sk = skillOptions[selected];
        const std::int32_t cost = sk->cost();
        if (sk->skill_race() == P3D::Battle::SkillRace_Phys)
        {
            if (actor->hp <= cost)
            {
                showBattleAlert(registry, *this, "Not enough HP", BattlePhase::CHOOSE_SKILL);
                return;
            }
        }
        else
        {
            if (actor->sp < cost)
            {
                showBattleAlert(registry, *this, "Not enough SP", BattlePhase::CHOOSE_SKILL);
                return;
            }
        }

        const auto st = sk->skill_type();
        if ((st == P3D::Battle::SkillType_Heal || st == P3D::Battle::SkillType_MultiHeal) &&
            !anyAlivePartyNeedsHeal(registry, *this))
        {
            showBattleAlert(registry, *this, "Party HP is already full", BattlePhase::CHOOSE_SKILL);
            return;
        }

        pendingSkill = sk;
        if (st == P3D::Battle::SkillType_MultiAttack || st == P3D::Battle::SkillType_MultiHeal)
        {
            deductSkillCost(*actor, *sk);
            bool anyOneMore = false;
            etl::string<128> summary;
            const bool healMulti = (st == P3D::Battle::SkillType_MultiHeal);
            for (entt::entity e : turnOrder)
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
            handlePostAction(registry, *this, summary, anyOneMore, false);
        }
        else
        {
            const bool healTarget = (sk->skill_target() == P3D::Battle::SkillTarget_OwnTeam ||
                                     sk->skill_target() == P3D::Battle::SkillTarget_Self);
            enterChooseTarget(registry, *this, healTarget);
        }
        break;
    }

    case BattlePhase::CHOOSE_PERSONA:
    {
        if (selected < 0 || static_cast<std::size_t>(selected) >= personaIndices.size())
        {
            return;
        }
        const std::uint8_t chosenIdx = personaIndices[selected];
        if (chosenIdx == actor->activePersonaIndex)
        {
            showBattleAlert(registry, *this, "Already using this Persona", BattlePhase::CHOOSE_PERSONA);
            return;
        }
        const auto* db = p3d::db::getBattleDb(registry);
        const TurnResult res = db ? resolveSwitchPersona(*actor, *db, static_cast<int>(chosenIdx)) : TurnResult{};
        if (!res.hit)
        {
            showBattleAlert(registry, *this, "Cannot switch Persona", BattlePhase::CHOOSE_ACTION);
            return;
        }
        char msgBuf[64];
        std::snprintf(msgBuf, sizeof(msgBuf), "Switched to: %s", res.actionName.c_str());
        showBattleAlert(registry, *this, msgBuf, BattlePhase::CHOOSE_ACTION);
        break;
    }

    case BattlePhase::CHOOSE_TARGET:
    {
        if (selected < 0 || static_cast<std::size_t>(selected) >= targetEntities.size())
        {
            return;
        }
        auto* tgt = registry.try_get<BattleActor>(targetEntities[selected]);
        if (!tgt)
        {
            enterChooseAction(registry, *this);
            return;
        }
        TurnResult res{};
        if (pendingAction == 0)
        {
            res = resolveAttackAction(*actor, *tgt);
        }
        else if (pendingSkill)
        {
            if (pendingSkill->skill_type() == P3D::Battle::SkillType_Heal && tgt->hp >= tgt->maxHp)
            {
                showBattleAlert(registry, *this, "HP is already full", BattlePhase::CHOOSE_TARGET);
                return;
            }
            deductSkillCost(*actor, *pendingSkill);
            res = resolvePersonaAction(*actor, tgt, *pendingSkill);
        }
        etl::string<128> summary;
        appendTurnResultText(summary, actor->name, res, tgt);
        handlePostAction(registry, *this, summary, res.oneMore, false);
        break;
    }

    case BattlePhase::CONFIRM_ALL_OUT_ATTACK:
        if (selected == 0) // Yes
        {
            const bool keepOneMore = pendingOneMore;
            pendingOneMore = false;
            allOutAttackOfferedThisKnockdown = true;
            const auto* db = p3d::db::getBattleDb(registry);
            const P3D::Battle::SkillDef* aoaSkill =
                (db && db->skills()) ? db->skills()->LookupByKey("all_out_attack") : nullptr;
            const BattleActor* playerActor = (playerEntity != entt::null && registry.valid(playerEntity))
                                                 ? registry.try_get<BattleActor>(playerEntity)
                                                 : nullptr;
            const BattleActor& leader = playerActor ? *playerActor : *actor;

            std::uint32_t participants = 0;
            for (entt::entity e : turnOrder)
            {
                if (const auto* a = registry.try_get<BattleActor>(e); a && a->canParticipateInAllOutAttack())
                {
                    ++participants;
                }
            }
            etl::string<128> summary;
            appendBounded(summary, "All-Out Attack!\n");
            for (entt::entity e : turnOrder)
            {
                if (auto* enemy = registry.try_get<BattleActor>(e); enemy && enemy->isEnemy() && enemy->hp > 0)
                {
                    const std::uint32_t dmg = BattleCalcs::allOutAttack(leader, *enemy, participants, aoaSkill);
                    enemy->hp = std::max<std::int32_t>(0, enemy->hp - static_cast<std::int32_t>(dmg));
                    enemy->knockedDown = false;
                    char line[64];
                    std::snprintf(line,
                                  sizeof(line),
                                  "%s: -%u HP (%d)\n",
                                  enemy->name,
                                  static_cast<unsigned>(dmg),
                                  static_cast<int>(enemy->hp));
                    appendBounded(summary, line);
                }
            }
            handlePostAction(registry, *this, summary, keepOneMore, false);
        }
        else // No
        {
            pendingOneMore = false;
            allOutAttackOfferedThisKnockdown = true;
            enterChooseAction(registry, *this);
        }
        break;

    default:
        break;
    }
}

void BattleContext::onCancel()
{
    if (!reg || !active)
    {
        return;
    }
    entt::registry& registry = *reg;
    switch (phase)
    {
    case BattlePhase::CHOOSE_SKILL:
    case BattlePhase::CHOOSE_PERSONA:
        enterChooseAction(registry, *this);
        break;
    case BattlePhase::CHOOSE_TARGET:
        if (pendingAction == 1)
        {
            enterChooseSkill(registry, *this);
        }
        else
        {
            enterChooseAction(registry, *this);
        }
        break;
    case BattlePhase::CONFIRM_ALL_OUT_ATTACK:
        pendingOneMore = false;
        allOutAttackOfferedThisKnockdown = true;
        enterChooseAction(registry, *this);
        break;
    case BattlePhase::CHOOSE_ACTION:
    default:
        // Root battle menu ignores cancel (matching original BattleMenu::prevOption)
        break;
    }
}

void BattleContext::onAlertDismissed()
{
    if (!reg || !active)
    {
        return;
    }
    entt::registry& registry = *reg;
    if (endBattleAfterAlert)
    {
        endBattleAfterAlert = false;
        endBattle(registry);
        return;
    }
    if (advanceAfterAlert)
    {
        advanceAfterAlert = false;
        advanceTurn(registry, *this);
        return;
    }
    switch (alertReturnPhase)
    {
    case BattlePhase::CHOOSE_SKILL:
        enterChooseSkill(registry, *this);
        break;
    case BattlePhase::CHOOSE_PERSONA:
        enterChoosePersona(registry, *this);
        break;
    case BattlePhase::CHOOSE_TARGET:
        enterChooseTarget(registry, *this, targetHeal);
        break;
    case BattlePhase::CONFIRM_ALL_OUT_ATTACK:
        enterConfirmAllOutAttack(registry, *this);
        break;
    case BattlePhase::ENEMY_TURN:
        phase = BattlePhase::ENEMY_TURN;
        break;
    case BattlePhase::CHOOSE_ACTION:
    default:
        enterChooseAction(registry, *this);
        break;
    }
}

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
    ctx.playerEntity = entt::null;
    ctx.turnOrder.clear();
    ctx.currentTurnIndex = 0;
    ctx.result = BattleResult{};
    ctx.phase = BattlePhase::INACTIVE;
    ctx.pendingAction = -1;
    ctx.pendingSkill = nullptr;
    ctx.advanceAfterAlert = false;
    ctx.endBattleAfterAlert = false;
    ctx.allOutAttackOfferedThisKnockdown = false;
    ctx.pendingOneMore = false;
    ctx.personaBeforeSwitch = -1;
    ctx.switchedPersonaThisTurn = false;

    const auto* playerDef = db->characters()->LookupByKey(playerId);
    if (!playerDef)
    {
        logMessage(LogSeverity::ERROR, "BattleSystem: missing player profile in battle_db.bin");
        return false;
    }
    ctx.playerEntity = spawnCharacterActor(registry, *db, *playerDef);
    if (!ctx.turnOrder.full())
    {
        ctx.turnOrder.push_back(ctx.playerEntity);
    }

    for (const char* pid : partyIds)
    {
        if (ctx.turnOrder.full())
        {
            break;
        }
        if (const auto* def = db->characters()->LookupByKey(pid))
        {
            ctx.turnOrder.push_back(spawnCharacterActor(registry, *db, *def));
        }
    }

    bool anyEnemy = false;
    for (const char* eid : enemyIds)
    {
        if (ctx.turnOrder.full())
        {
            break;
        }
        if (const auto* def = db->enemies()->LookupByKey(eid))
        {
            ctx.turnOrder.push_back(spawnEnemyActor(registry, *db, *def));
            anyEnemy = true;
        }
    }

    if (!anyEnemy)
    {
        destroyBattleEntities(registry, ctx);
        ctx.active = false;
        ctx.phase = BattlePhase::INACTIVE;
        logMessage(LogSeverity::ERROR, "BattleSystem: no enemies resolved from battle_db.bin");
        return false;
    }

    const ae::q20_12_t partyBoost =
        ae::q20_12_t{1.2} + ae::math::div(ae::q20_12_t{std::rand() % 200}, ae::q20_12_t{1000});
    for (entt::entity e : ctx.turnOrder)
    {
        auto& a = registry.get<BattleActor>(e);
        const ae::q20_12_t ag{a.stats ? a.stats->ag() : 1};
        a.currentTurnOrderAgility = a.isEnemy() ? ag : (ag * partyBoost);
    }

    std::sort(ctx.turnOrder.begin(),
              ctx.turnOrder.end(),
              [&](entt::entity a, entt::entity b)
              {
                  const auto& actorA = registry.get<BattleActor>(a);
                  const auto& actorB = registry.get<BattleActor>(b);
                  if (condition == BattleStartCondition::PLAYER_ADVANTAGE && actorA.isEnemy() != actorB.isEnemy())
                  {
                      return !actorA.isEnemy();
                  }
                  if (condition == BattleStartCondition::ENEMY_ADVANTAGE && actorA.isEnemy() != actorB.isEnemy())
                  {
                      return actorA.isEnemy();
                  }
                  return actorA.currentTurnOrderAgility > actorB.currentTurnOrderAgility;
              });

    ctx.active = true;

    aegis::audio::stopAudio(registry);
    aegis::audio::registerAudio(
        registry,
        getAudioFilepath(registry, AudioType::BATTLE, static_cast<int>(BattleAudio::MASS_DESTRUCTION)),
        getLoopStart(registry, AudioType::BATTLE, static_cast<int>(BattleAudio::MASS_DESTRUCTION)),
        getLoopEnd(registry, AudioType::BATTLE, static_cast<int>(BattleAudio::MASS_DESTRUCTION)));
    aegis::audio::playAudio();

    hideUIScreen(registry, "menu_hud");
    showUIScreen(registry, "battle_menu");

    if (auto* listW = findUIWidget(registry, "battle_menu", "battle_list"))
    {
        if (auto* list = etl::get_if<UIList>(&listW->data()))
        {
            list->onSelect = etl::delegate<void(int)>::create<BattleContext, &BattleContext::onSelect>(ctx);
            list->onCancel = etl::delegate<void()>::create<BattleContext, &BattleContext::onCancel>(ctx);
            list->onAlertDismissed =
                etl::delegate<void()>::create<BattleContext, &BattleContext::onAlertDismissed>(ctx);
        }
    }

    const auto& first = registry.get<BattleActor>(ctx.turnOrder.front());
    ctx.personaBeforeSwitch = first.isEnemy() ? -1 : static_cast<int>(first.activePersonaIndex);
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
        destroyBattleEntities(registry, *ctx);
        ctx->active = false;
        ctx->phase = BattlePhase::INACTIVE;
        ctx->endBattleAfterAlert = false;
        ctx->allOutAttackOfferedThisKnockdown = false;
        ctx->pendingOneMore = false;
        ctx->personaBeforeSwitch = -1;
        ctx->switchedPersonaThisTurn = false;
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
        BattleActor* target = pickRandomAliveParty(registry, *ctx);
        const auto* skill = pickEnemySkill(*db, *actor);
        if (target && skill)
        {
            const TurnResult res = resolveEnemyAction(*actor, *target, *skill);
            etl::string<128> summary;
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
