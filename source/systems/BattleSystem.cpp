#include "systems/BattleSystem.hpp"
#include "core/globals.hpp"
#include "core/logger.hpp"
#include "data/BattleDb.hpp"
#include "data/audioDb.hpp"
#include "systems/AudioSystem.hpp"
#include "ui/ui.hpp"

#include <algorithm>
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

BattleParticipant* firstAliveEnemy(BattleContext& ctx)
{
    for (auto& e : ctx.enemyActors)
    {
        if (e && e->hp > 0)
        {
            return e.get();
        }
    }
    return nullptr;
}

BattleParticipant* firstAliveParty(BattleContext& ctx)
{
    if (ctx.playerActor && ctx.playerActor->hp > 0)
    {
        return ctx.playerActor.get();
    }
    for (auto& p : ctx.partyActors)
    {
        if (p && p->hp > 0)
        {
            return p.get();
        }
    }
    return nullptr;
}

void advanceTurn(entt::registry& registry, BattleContext& ctx)
{
    if (!firstAliveEnemy(ctx))
    {
        ctx.result.playerDied = false;
        endBattle(registry);
        return;
    }
    if (!firstAliveParty(ctx))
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
        BattleParticipant* cur = ctx.turnOrder[ctx.currentTurnIndex];
        if (cur && cur->hp > 0)
        {
            updateBattleStatusWidget(
                registry, ctx, cur->name + " HP:" + std::to_string(cur->hp) + "/" + std::to_string(cur->maxHp));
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
    (void)condition;
    auto& ctx = registry.ctx().contains<BattleContext>() ? registry.ctx().get<BattleContext>()
                                                         : registry.ctx().emplace<BattleContext>();
    ctx.playerActor.reset();
    ctx.partyActors.clear();
    ctx.enemyActors.clear();
    ctx.turnOrder.clear();
    ctx.currentTurnIndex = 0;
    ctx.result = Event::BattleResult{};

    const auto* playerProf = p3d::db::getCharacterProfile(registry, playerId);
    if (!playerProf)
    {
        logMessage(LogSeverity::ERROR, "BattleSystem: missing player profile in battle_db.bin");
        return false;
    }

    CharacterProfile playerCopy = *playerProf;
    ctx.playerActor = std::make_unique<Player>(playerCopy);
    ctx.turnOrder.push_back(ctx.playerActor.get());

    for (const char* pid : partyIds)
    {
        if (const auto* prof = p3d::db::getCharacterProfile(registry, pid))
        {
            CharacterProfile copy = *prof;
            ctx.partyActors.push_back(std::make_unique<PartyMember>(copy));
            ctx.turnOrder.push_back(ctx.partyActors.back().get());
        }
    }

    for (const char* eid : enemyIds)
    {
        if (const auto* prof = p3d::db::getEnemyProfile(registry, eid))
        {
            EnemyProfile copy = *prof;
            ctx.enemyActors.push_back(std::make_unique<Enemy>(copy));
            ctx.turnOrder.push_back(ctx.enemyActors.back().get());
        }
    }

    if (ctx.enemyActors.empty())
    {
        logMessage(LogSeverity::ERROR, "BattleSystem: no enemies resolved from battle_db.bin");
        return false;
    }

    // Sort turn order by agility descending
    std::sort(ctx.turnOrder.begin(),
              ctx.turnOrder.end(),
              [](BattleParticipant* a, BattleParticipant* b)
              { return a->getBattleStats()->ag > b->getBattleStats()->ag; });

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

    BattleParticipant* first = ctx.turnOrder.front();
    updateBattleStatusWidget(
        registry, ctx, first->name + " HP:" + std::to_string(first->hp) + "/" + std::to_string(first->maxHp));
    return true;
}

void endBattle(entt::registry& registry)
{
    if (auto* ctx = registry.ctx().find<BattleContext>())
    {
        ctx->active = false;
        ctx->turnOrder.clear();
        ctx->enemyActors.clear();
        ctx->partyActors.clear();
        ctx->playerActor.reset();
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
    if (!ctx || !ctx->active || ctx->turnOrder.empty())
    {
        return;
    }

    BattleParticipant* actor = ctx->turnOrder[ctx->currentTurnIndex];
    if (!actor || actor->hp <= 0)
    {
        advanceTurn(registry, *ctx);
        return;
    }

    // Enemy AI turn
    if (actor->participantType == ParticipantType::Enemy)
    {
        BattleParticipant* target = firstAliveParty(*ctx);
        if (target && actor->baseAttackAction)
        {
            const u32 dmg = BattleCalcs::attack(*actor, *target, *actor->baseAttackAction);
            target->hp = (target->hp > static_cast<s32>(dmg)) ? (target->hp - static_cast<s32>(dmg)) : 0;
        }
        advanceTurn(registry, *ctx);
        return;
    }

    // Player / Party turn driven by battle_menu UIList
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

    auto* partyActor = static_cast<PartyMember*>(actor);
    BattleParticipant* enemyTarget = firstAliveEnemy(*ctx);

    switch (selected)
    {
    case 0: // Attack
        if (enemyTarget)
        {
            ctx->attackAction.resolve(partyActor, enemyTarget);
        }
        break;
    case 1: // Skill (first Persona skill)
        if (enemyTarget && partyActor->curPersona && partyActor->curPersona->skillCount > 0)
        {
            ctx->personaAction.resolve(partyActor, enemyTarget, partyActor->curPersona->skills[0]);
        }
        break;
    case 2: // Switch Persona (for player)
        if (actor->participantType == ParticipantType::Player)
        {
            ctx->switchPersonaAction.resolve(partyActor, partyActor);
        }
        break;
    case 3: // Guard
        ctx->guardAction.resolve(partyActor, partyActor);
        break;
    case 4: // Escape
        ctx->result.playerDied = false;
        endBattle(registry);
        return;
    default:
        break;
    }

    advanceTurn(registry, *ctx);
}

} // namespace p3d
