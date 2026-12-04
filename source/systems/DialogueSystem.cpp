#include "systems/DialogueSystem.hpp"
#include "core/globals.hpp"
#include "core/logger.hpp"
#include "ui/ui.hpp"
#include "utils/FlatBufferLoader.hpp"

#include <cstdlib>
#include <nds.h>

namespace p3d
{
namespace
{
std::string expandDialogueMarkup(const std::string& input)
{
    std::string out;
    out.reserve(input.size());
    for (std::size_t i = 0; i < input.size();)
    {
        if (input.compare(i, 7, "{color:") == 0)
        {
            const std::size_t close = input.find('}', i + 7);
            if (close != std::string::npos)
            {
                const std::string arg = input.substr(i + 7, close - (i + 7));
                out.push_back(static_cast<char>(0xFF));
                out.push_back(static_cast<char>(0x01));
                out.push_back(arg == "reset" ? static_cast<char>(0xFF)
                                             : static_cast<char>(std::atoi(arg.c_str()) & 0xFF));
                i = close + 1;
                continue;
            }
        }
        out.push_back(input[i++]);
    }
    return out;
}

void applyNodeToWidgets(entt::registry& registry, DialogueContext& ctx, const Types::DialogueNodeDef* node)
{
    if (!node)
    {
        endDialogue(registry);
        return;
    }

    ctx.currentNode = node;
    ctx.speakerText = node->speaker() ? node->speaker()->str() : "";
    ctx.bodyText = node->text() ? expandDialogueMarkup(node->text()->str()) : "";
    ctx.showingChoices = false;
    ctx.choiceLabels.clear();
    ctx.choiceTargets.clear();

    if (auto* speakerW = findUIWidget(registry, "dialogue", "dialogue_speaker"))
    {
        if (auto* tb = etl::get_if<UITextBox>(&speakerW->data()))
        {
            tb->text = etl::string_view(ctx.speakerText.data(), ctx.speakerText.size());
            tb->dirty = true;
        }
    }

    if (auto* bodyW = findUIWidget(registry, "dialogue", "dialogue_body"))
    {
        if (auto* tb = etl::get_if<UITextBox>(&bodyW->data()))
        {
            tb->text = etl::string_view(ctx.bodyText.data(), ctx.bodyText.size());
            tb->dirty = true;
        }
    }

    if (auto* choicesW = findUIWidget(registry, "dialogue", "dialogue_choices"))
    {
        choicesW->setVisible(false);
        if (auto* list = etl::get_if<UIList>(&choicesW->data()))
        {
            list->items.clear();
            list->selectedIndex = 0;
            list->scrollOffset = 0;
            list->active = false;
            list->dirty = true;
        }
    }
}

void showNodeChoices(entt::registry& registry, DialogueContext& ctx)
{
    if (!ctx.currentNode || !ctx.currentNode->choices() || ctx.currentNode->choices()->size() == 0)
    {
        return;
    }

    ctx.choiceLabels.clear();
    ctx.choiceTargets.clear();
    for (flatbuffers::uoffset_t i = 0; i < ctx.currentNode->choices()->size(); ++i)
    {
        const auto* ch = ctx.currentNode->choices()->Get(i);
        if (ch)
        {
            ctx.choiceLabels.push_back(ch->label() ? ch->label()->str() : "");
            ctx.choiceTargets.push_back(ch->next_node());
        }
    }

    if (auto* choicesW = findUIWidget(registry, "dialogue", "dialogue_choices"))
    {
        choicesW->setVisible(true);
        if (auto* list = etl::get_if<UIList>(&choicesW->data()))
        {
            list->items.clear();
            for (const auto& lbl : ctx.choiceLabels)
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
    }
    ctx.showingChoices = true;
}
} // namespace

bool startDialogue(entt::registry& registry, const std::string& binPath)
{
    auto& ctx = registry.ctx().contains<DialogueContext>() ? registry.ctx().get<DialogueContext>()
                                                           : registry.ctx().emplace<DialogueContext>();
    ctx.buffer.clear();
    ctx.graph = aegis::io::loadFlatBuffer<Types::DialogueGraph>(binPath, Types::VerifyDialogueGraphBuffer, ctx.buffer);
    if (!ctx.graph || !ctx.graph->nodes())
    {
        logMessage(LogSeverity::ERROR, "DialogueSystem: failed to load " + binPath);
        ctx.active = false;
        return false;
    }

    const auto* start = ctx.graph->nodes()->LookupByKey(ctx.graph->start_node());
    if (!start)
    {
        ctx.active = false;
        return false;
    }

    ctx.active = true;
    hideUIScreen(registry, "menu_hud");
    showUIScreen(registry, "dialogue");
    applyNodeToWidgets(registry, ctx, start);
    return true;
}

void endDialogue(entt::registry& registry)
{
    if (auto* ctx = registry.ctx().find<DialogueContext>())
    {
        ctx->active = false;
        ctx->currentNode = nullptr;
        ctx->showingChoices = false;
    }
    hideUIScreen(registry, "dialogue");
    showUIScreen(registry, "menu_hud");
}

bool isDialogueActive(const entt::registry& registry)
{
    const auto* ctx = registry.ctx().find<DialogueContext>();
    return ctx != nullptr && ctx->active;
}

void dialogueSystem(entt::registry& registry)
{
    auto* ctx = registry.ctx().find<DialogueContext>();
    if (!ctx || !ctx->active || !ctx->graph || !ctx->currentNode)
    {
        return;
    }

    if ((systemKeysDown & KEY_A) == 0)
    {
        return;
    }

    if (ctx->showingChoices)
    {
        int selected = 0;
        if (auto* choicesW = findUIWidget(registry, "dialogue", "dialogue_choices"))
        {
            if (auto* list = etl::get_if<UIList>(&choicesW->data()))
            {
                selected = list->selectedIndex;
            }
        }
        if (selected >= 0 && static_cast<std::size_t>(selected) < ctx->choiceTargets.size())
        {
            const auto* next = ctx->graph->nodes()->LookupByKey(ctx->choiceTargets[selected]);
            applyNodeToWidgets(registry, *ctx, next);
        }
        else
        {
            endDialogue(registry);
        }
        return;
    }

    if (auto* uiCtx = registry.ctx().find<UIContext>(); uiCtx && uiCtx->textSub && !uiCtx->textSub->appearTextDone())
    {
        if (uiCtx->textSub->appearTextPaused())
        {
            uiCtx->textSub->appearTextNextPage();
        }
        else
        {
            uiCtx->textSub->appearTextSkip();
        }
        return;
    }

    if (ctx->currentNode->choices() && ctx->currentNode->choices()->size() > 0)
    {
        showNodeChoices(registry, *ctx);
        return;
    }

    const std::int32_t nextId = ctx->currentNode->next_node();
    if (nextId < 0)
    {
        endDialogue(registry);
        return;
    }

    applyNodeToWidgets(registry, *ctx, ctx->graph->nodes()->LookupByKey(nextId));
}

} // namespace p3d
