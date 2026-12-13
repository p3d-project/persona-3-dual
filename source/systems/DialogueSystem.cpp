/**
 * @file    DialogueSystem.cpp
 * @brief   Implements data-driven dialogue playback, bust loading, and choice branching.
 * @author  Taha Rashid (TheBossT910 / thebosst)
 */

#include "systems/DialogueSystem.hpp"
#include "components/TextLayer.hpp"
#include "core/Logger.hpp"
#include "hal/Input.hpp"
#include "systems/TextSystem.hpp"
#include "ui/UI.hpp"
#include "utils/FlatBufferLoader.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <etl/string_view.h>
#include <etl/vector.h>

namespace p3d
{
namespace
{
constexpr int DIALOGUE_BOX_SPRITE_COUNT = 34;

void expandDialogueMarkup(etl::string_view input, etl::string<256>& out)
{
    out.clear();
    for (std::size_t i = 0; i < input.size() && !out.full();)
    {
        if (i + 7 <= input.size() && std::memcmp(input.data() + i, "{color:", 7) == 0)
        {
            const std::size_t close = input.find('}', i + 7);
            if (close != etl::string_view::npos)
            {
                const std::size_t argLen = close - (i + 7);
                char argBuf[16];
                const std::size_t copyLen = std::min<std::size_t>(argLen, sizeof(argBuf) - 1);
                std::memcpy(argBuf, input.data() + i + 7, copyLen);
                argBuf[copyLen] = '\0';

                if (out.size() + 3 <= out.max_size())
                {
                    out.push_back(static_cast<char>(kTextInstructionMarker));
                    out.push_back(static_cast<char>(TextOpcode::COLOR_CHANGE));
                    out.push_back(std::strcmp(argBuf, "reset") == 0 ? static_cast<char>(kTextColorReset)
                                                                    : static_cast<char>(std::atoi(argBuf) & 0xFF));
                }
                i = close + 1;
                continue;
            }
        }
        out.push_back(input[i++]);
    }
}

void setDialogueBoxOffsetY(entt::registry& registry, int offsetY)
{
    char idBuf[16];
    for (int i = 0; i < DIALOGUE_BOX_SPRITE_COUNT; ++i)
    {
        std::snprintf(idBuf, sizeof(idBuf), "dlg_%d", i);
        if (auto* w = findUIWidget(registry, "dialogue", idBuf))
        {
            if (auto* sp = etl::get_if<UISprite>(&w->data()))
            {
                sp->offsetY = offsetY;
            }
        }
    }
}

void beginClosingDialogue(entt::registry& registry, DialogueContext& ctx)
{
    if (ctx.phase == DialoguePhase::CLOSING || ctx.phase == DialoguePhase::INACTIVE)
    {
        return;
    }
    ctx.phase = DialoguePhase::CLOSING;
    ctx.showingChoices = false;
    ctx.currentBustId = -1;
    clearUIText(registry);
    clearUISpriteGroup(registry, "dialogue", "dialogue_bust");

    if (auto* choicesW = findUIWidget(registry, "dialogue", "dialogue_choices"))
    {
        choicesW->setVisible(false);
        if (auto* list = etl::get_if<UIList>(&choicesW->data()))
        {
            list->active = false;
        }
    }

    ctx.panelHandle.cancel();
    if (auto* tree = getUIScreenTree(registry, "dialogue"))
    {
        ctx.panelHandle = tree->animator_.animate(ctx.panelOffsetY)
                              .from(ctx.panelOffsetY)
                              .to(ae::q20_12_t{40})
                              .duration(180)
                              .ease(UIEase::IN_CUBIC)
                              .start();
    }
    else
    {
        endDialogue(registry);
    }
}

void applyNodeBust(entt::registry& registry, DialogueContext& ctx, std::int32_t bustId)
{
    if (bustId == ctx.currentBustId)
    {
        return;
    }
    ctx.currentBustId = bustId;

    if (bustId < 0 || !ctx.graph || !ctx.graph->busts())
    {
        clearUISpriteGroup(registry, "dialogue", "dialogue_bust");
        return;
    }

    const Types::DialogueBustDef* matchedBust = nullptr;
    for (flatbuffers::uoffset_t i = 0; i < ctx.graph->busts()->size(); ++i)
    {
        const auto* b = ctx.graph->busts()->Get(i);
        if (b && b->id() == bustId)
        {
            matchedBust = b;
            break;
        }
    }

    if (!matchedBust || !matchedBust->sprites())
    {
        clearUISpriteGroup(registry, "dialogue", "dialogue_bust");
        return;
    }

    etl::vector<UISpriteGroupItem, maxUISpriteGroupItems> items;
    for (flatbuffers::uoffset_t i = 0; i < matchedBust->sprites()->size() && !items.full(); ++i)
    {
        const auto* s = matchedBust->sprites()->Get(i);
        if (!s || !s->asset_path() || s->asset_path()->size() == 0)
        {
            continue;
        }

        UISpriteGroupItem item{};
        const std::size_t pathLen = std::min<std::size_t>(s->asset_path()->size(), item.assetPath.max_size());
        item.assetPath.assign(s->asset_path()->c_str(), pathLen);
        item.width = s->sprite_size();
        item.height = s->sprite_size();
        item.colorFormat = s->color_format();
        item.x = s->x();
        item.y = s->y();
        item.priority = s->priority();
        items.push_back(item);
    }

    setUISpriteGroupItems(registry, "dialogue", "dialogue_bust", items, true);
}

void preloadDialogueBusts(const Types::DialogueGraph* graph)
{
    if (!graph || !graph->busts())
    {
        return;
    }

    etl::vector<etl::string_view, 32> paths;
    for (flatbuffers::uoffset_t bIdx = 0; bIdx < graph->busts()->size() && !paths.full(); ++bIdx)
    {
        const auto* bust = graph->busts()->Get(bIdx);
        if (!bust || !bust->sprites())
        {
            continue;
        }
        for (flatbuffers::uoffset_t sIdx = 0; sIdx < bust->sprites()->size() && !paths.full(); ++sIdx)
        {
            const auto* s = bust->sprites()->Get(sIdx);
            if (s && s->asset_path() && s->asset_path()->size() > 0)
            {
                paths.emplace_back(s->asset_path()->c_str(), s->asset_path()->size());
            }
        }
    }

    if (!paths.empty())
    {
        preloadUISpriteGroupAssets(etl::span<const etl::string_view>(paths.data(), paths.size()));
    }
}

void applyNodeToWidgets(entt::registry& registry, DialogueContext& ctx, const Types::DialogueNodeDef* node)
{
    if (!node)
    {
        beginClosingDialogue(registry, ctx);
        return;
    }

    ctx.currentNode = node;
    ctx.speakerText.clear();
    if (node->speaker())
    {
        ctx.speakerText.assign(node->speaker()->c_str(),
                               std::min<std::size_t>(node->speaker()->size(), ctx.speakerText.max_size()));
    }
    if (node->text())
    {
        expandDialogueMarkup(etl::string_view(node->text()->c_str(), node->text()->size()), ctx.bodyText);
    }
    else
    {
        ctx.bodyText.clear();
    }
    ctx.showingChoices = false;
    ctx.choiceLabels.clear();
    ctx.choiceTargets.clear();

    clearUIText(registry);
    setUIScreenSpritePalette(registry, "dialogue", 0);
    applyNodeBust(registry, ctx, node->bust_id());

    if (auto* speakerW = findUIWidget(registry, "dialogue", "dialogue_speaker"))
    {
        if (auto* lbl = etl::get_if<UILabel>(&speakerW->data()))
        {
            lbl->text = etl::string_view(ctx.speakerText.data(), ctx.speakerText.size());
            lbl->color = static_cast<std::uint8_t>(TextColor::RICH_BLUE);
            lbl->bold = true;
            lbl->dirty = true;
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
    for (flatbuffers::uoffset_t i = 0; i < ctx.currentNode->choices()->size() && !ctx.choiceLabels.full(); ++i)
    {
        const auto* ch = ctx.currentNode->choices()->Get(i);
        if (ch)
        {
            etl::string<64> label;
            if (ch->label())
            {
                const std::size_t len = std::min<std::size_t>(ch->label()->size(), label.max_size());
                label.assign(ch->label()->c_str(), len);
            }
            ctx.choiceLabels.push_back(label);
            ctx.choiceTargets.push_back(ch->next_node());
        }
    }

    setUIScreenSpritePalette(registry, "dialogue", 1);

    if (auto* speakerW = findUIWidget(registry, "dialogue", "dialogue_speaker"))
    {
        if (auto* lbl = etl::get_if<UILabel>(&speakerW->data()))
        {
            lbl->color = static_cast<std::uint8_t>(TextColor::ACCENT_1);
            lbl->dirty = true;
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

void DialogueContext::onChoiceSelect(int selected)
{
    if (!reg || !showingChoices || !graph || !graph->nodes())
    {
        return;
    }
    consumeUIKeys(*reg, aegis::hal::keyBit(aegis::hal::Key::A));
    if (selected >= 0 && static_cast<std::size_t>(selected) < choiceTargets.size())
    {
        const auto* next = graph->nodes()->LookupByKey(choiceTargets[selected]);
        applyNodeToWidgets(*reg, *this, next);
    }
    else
    {
        beginClosingDialogue(*reg, *this);
    }
}

bool startDialogue(entt::registry& registry, const std::string& binPath)
{
    auto& ctx = registry.ctx().contains<DialogueContext>() ? registry.ctx().get<DialogueContext>()
                                                           : registry.ctx().emplace<DialogueContext>();
    ctx.reg = &registry;
    ctx.buffer.clear();
    ctx.graph = aegis::io::loadFlatBuffer<Types::DialogueGraph>(binPath, Types::VerifyDialogueGraphBuffer, ctx.buffer);
    if (!ctx.graph || !ctx.graph->nodes())
    {
        logMessage(LogSeverity::ERROR, "DialogueSystem: failed to load " + binPath);
        ctx.active = false;
        ctx.phase = DialoguePhase::INACTIVE;
        return false;
    }

    const auto* start = ctx.graph->nodes()->LookupByKey(ctx.graph->start_node());
    if (!start)
    {
        ctx.active = false;
        ctx.phase = DialoguePhase::INACTIVE;
        return false;
    }

    ctx.active = true;
    ctx.phase = DialoguePhase::OPENING;
    ctx.currentNode = start;
    ctx.currentBustId = -1;
    ctx.showingChoices = false;
    ctx.speakerText.clear();
    ctx.bodyText.clear();
    ctx.panelHandle.cancel();
    ctx.panelOffsetY = ae::q20_12_t{40};

    hideUIScreen(registry, "menu_hud");
    showUIScreen(registry, "dialogue");
    setUIScreenSpritePalette(registry, "dialogue", 0);
    setDialogueBoxOffsetY(registry, 40);

    if (auto* speakerW = findUIWidget(registry, "dialogue", "dialogue_speaker"))
    {
        if (auto* lbl = etl::get_if<UILabel>(&speakerW->data()))
        {
            lbl->text = "";
            lbl->dirty = false;
        }
    }
    if (auto* bodyW = findUIWidget(registry, "dialogue", "dialogue_body"))
    {
        if (auto* tb = etl::get_if<UITextBox>(&bodyW->data()))
        {
            tb->text = "";
            tb->dirty = false;
        }
    }
    if (auto* choicesW = findUIWidget(registry, "dialogue", "dialogue_choices"))
    {
        choicesW->setVisible(false);
        if (auto* list = etl::get_if<UIList>(&choicesW->data()))
        {
            list->active = false;
            list->onSelect = etl::delegate<void(int)>::create<DialogueContext, &DialogueContext::onChoiceSelect>(ctx);
        }
    }

    preloadDialogueBusts(ctx.graph);

    if (auto* tree = getUIScreenTree(registry, "dialogue"))
    {
        ctx.panelHandle = tree->animator_.animate(ctx.panelOffsetY)
                              .from(ae::q20_12_t{40})
                              .to(ae::q20_12_t{0})
                              .duration(220)
                              .ease(UIEase::OUT_CUBIC)
                              .start();
    }
    else
    {
        ctx.phase = DialoguePhase::ACTIVE;
        applyNodeToWidgets(registry, ctx, start);
    }

    return true;
}

void endDialogue(entt::registry& registry)
{
    if (auto* ctx = registry.ctx().find<DialogueContext>())
    {
        ctx->panelHandle.cancel();
        ctx->panelOffsetY = ae::q20_12_t{0};
        ctx->active = false;
        ctx->phase = DialoguePhase::INACTIVE;
        ctx->currentNode = nullptr;
        ctx->currentBustId = -1;
        ctx->showingChoices = false;
    }
    setDialogueBoxOffsetY(registry, 0);
    clearUISpriteGroup(registry, "dialogue", "dialogue_bust");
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
    if (!ctx || !ctx->active)
    {
        return;
    }

    if (ctx->phase == DialoguePhase::OPENING)
    {
        if (isUISpriteGroupPreloadDone())
        {
            finishUISpriteGroupPreload();
        }
        setDialogueBoxOffsetY(registry, static_cast<int>(ctx->panelOffsetY));
        if (!ctx->panelHandle.isValid())
        {
            setDialogueBoxOffsetY(registry, 0);
            ctx->phase = DialoguePhase::ACTIVE;
            applyNodeToWidgets(registry, *ctx, ctx->currentNode);
        }
        return;
    }

    if (ctx->phase == DialoguePhase::CLOSING)
    {
        setDialogueBoxOffsetY(registry, static_cast<int>(ctx->panelOffsetY));
        if (!ctx->panelHandle.isValid())
        {
            consumeUIKeys(registry,
                          aegis::hal::keyBit(aegis::hal::Key::A) | aegis::hal::keyBit(aegis::hal::Key::B) |
                              aegis::hal::keyBit(aegis::hal::Key::START));
            endDialogue(registry);
        }
        return;
    }

    if (!ctx->graph || !ctx->currentNode)
    {
        beginClosingDialogue(registry, *ctx);
        return;
    }

    auto* uiCtx = registry.ctx().find<UIContext>();
    const std::uint32_t keysDown = uiCtx ? uiCtx->keysDown : 0u;

    if ((keysDown & aegis::hal::keyBit(aegis::hal::Key::START)) != 0)
    {
        consumeUIKeys(registry, aegis::hal::keyBit(aegis::hal::Key::START));
        beginClosingDialogue(registry, *ctx);
        return;
    }

    if (ctx->showingChoices)
    {
        return;
    }

    // Auto-show choices once typewriter completes on a choice node (guard !tb->dirty for choice-to-choice transitions)
    bool bodyDirty = false;
    if (auto* bodyW = findUIWidget(registry, "dialogue", "dialogue_body"))
    {
        if (const auto* tb = etl::get_if<UITextBox>(&bodyW->data()))
        {
            bodyDirty = tb->dirty;
        }
    }
    const bool textDone = (!uiCtx || !uiCtx->textSub || aegis::text::appearTextDone(*uiCtx->textSub));
    if (!bodyDirty && textDone && ctx->currentNode->choices() && ctx->currentNode->choices()->size() > 0)
    {
        showNodeChoices(registry, *ctx);
        return;
    }

    const bool pressedA = (keysDown & aegis::hal::keyBit(aegis::hal::Key::A)) != 0;
    const bool pressedB = (keysDown & aegis::hal::keyBit(aegis::hal::Key::B)) != 0;
    if (!pressedA && !pressedB)
    {
        return;
    }

    consumeUIKeys(registry, aegis::hal::keyBit(aegis::hal::Key::A) | aegis::hal::keyBit(aegis::hal::Key::B));

    if (uiCtx && uiCtx->textSub && !aegis::text::appearTextDone(*uiCtx->textSub))
    {
        if (aegis::text::appearTextPaused(*uiCtx->textSub))
        {
            aegis::text::appearTextNextPage(*uiCtx->textSub);
        }
        else
        {
            aegis::text::appearTextSkip(*uiCtx->textSub);
        }
        return;
    }

    if (pressedB)
    {
        const std::int32_t prevId = ctx->currentNode->prev_node();
        if (prevId < 0)
        {
            beginClosingDialogue(registry, *ctx);
            return;
        }
        applyNodeToWidgets(registry, *ctx, ctx->graph->nodes()->LookupByKey(prevId));
        return;
    }

    const std::int32_t nextId = ctx->currentNode->next_node();
    if (nextId < 0)
    {
        beginClosingDialogue(registry, *ctx);
        return;
    }

    applyNodeToWidgets(registry, *ctx, ctx->graph->nodes()->LookupByKey(nextId));
}

} // namespace p3d
