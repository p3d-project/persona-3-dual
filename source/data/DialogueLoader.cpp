#include "data/DialogueLoader.hpp"
#include "core/logger.hpp"
#include "utils/FlatBufferLoader.hpp"

#include <nds.h>

namespace p3d::db
{

namespace
{
SpriteSize mapSpriteSize(std::int32_t sizePx)
{
    switch (sizePx)
    {
    case 8:
        return SpriteSize_8x8;
    case 16:
        return SpriteSize_16x16;
    case 32:
        return SpriteSize_32x32;
    case 64:
    default:
        return SpriteSize_64x64;
    }
}

SpriteColorFormat mapColorFormat(std::int32_t format)
{
    return (format == 256) ? SpriteColorFormat_256Color : SpriteColorFormat_16Color;
}
} // namespace

void DialogueGraphInstance::clear()
{
    startNode = nullptr;
    nodes.clear();
    bustPayloads.fill({});
    bustPayloadStorage.clear();
    assetPaths.clear();
    renderStates.clear();
    graphics.clear();
    sprites.clear();
    graph = nullptr;
    buffer.clear();
}

bool DialogueGraphInstance::load(const std::string& binPath)
{
    clear();

    const auto* loaded =
        aegis::io::loadFlatBuffer<Types::DialogueGraph>(binPath, Types::VerifyDialogueGraphBuffer, buffer);
    if (!loaded || !loaded->nodes())
    {
        logMessage(LogSeverity::ERROR, "Failed to load DialogueGraph from: " + binPath);
        clear();
        return false;
    }

    graph = loaded;

    // 1. Materialize bust sprite groups
    std::unordered_map<std::uint16_t, std::size_t> bustIdToIndex;
    if (const auto* busts = graph->busts())
    {
        bustPayloadStorage.resize(busts->size());
        for (flatbuffers::uoffset_t i = 0; i < busts->size(); ++i)
        {
            const auto* bustDef = busts->Get(i);
            if (!bustDef || !bustDef->sprites())
            {
                continue;
            }

            bustIdToIndex[bustDef->id()] = static_cast<std::size_t>(i);
            auto& payloadVec = bustPayloadStorage[i];
            payloadVec.reserve(bustDef->sprites()->size());

            for (flatbuffers::uoffset_t j = 0; j < bustDef->sprites()->size(); ++j)
            {
                const auto* sdef = bustDef->sprites()->Get(j);
                if (!sdef)
                {
                    continue;
                }

                Sprite& spr = sprites.emplace_back(
                    Sprite{mapSpriteSize(sdef->sprite_size()), mapColorFormat(sdef->color_format())});
                GraphicAsset& gfx = graphics.emplace_back(GraphicAsset{});
                SpriteRenderState& srs =
                    renderStates.emplace_back(SpriteRenderState{spr, sdef->x(), sdef->y(), sdef->priority()});
                std::string& path = assetPaths.emplace_back(sdef->asset_path() ? sdef->asset_path()->str() : "");

                payloadVec.emplace_back(SpritePayload{srs, path, gfx, sdef->sprite_type(), sdef->sprite_variant()});
            }

            if (i < bustPayloads.size())
            {
                bustPayloads[i] = etl::span<SpritePayload>(payloadVec.data(), payloadVec.size());
            }
        }
    }

    // 2. Allocate all dialogue nodes first so pointers are stable
    const auto* fbNodes = graph->nodes();
    nodes.resize(fbNodes->size());
    std::unordered_map<std::int32_t, Dialogue*> nodeIdMap;
    nodeIdMap.reserve(fbNodes->size());

    for (flatbuffers::uoffset_t i = 0; i < fbNodes->size(); ++i)
    {
        const auto* nd = fbNodes->Get(i);
        if (nd)
        {
            nodeIdMap[nd->id()] = &nodes[i];
        }
    }

    // 3. Populate node fields and link prev / next / choices
    for (flatbuffers::uoffset_t i = 0; i < fbNodes->size(); ++i)
    {
        const auto* nd = fbNodes->Get(i);
        if (!nd)
        {
            continue;
        }

        Dialogue& out = nodes[i];
        out.name = nd->speaker() ? nd->speaker()->str() : "";
        out.text = nd->text() ? expandDialogueMarkup(nd->text()->str()) : "";

        if (nd->bust_id() >= 0)
        {
            auto it = bustIdToIndex.find(static_cast<std::uint16_t>(nd->bust_id()));
            if (it != bustIdToIndex.end() && it->second < bustPayloads.size())
            {
                out.spritePayload = bustPayloads[it->second];
            }
        }

        auto prevIt = nodeIdMap.find(nd->prev_node());
        out.prev = (prevIt != nodeIdMap.end()) ? prevIt->second : nullptr;

        auto nextIt = nodeIdMap.find(nd->next_node());
        out.next = (nextIt != nodeIdMap.end()) ? nextIt->second : nullptr;

        out.selections.clear();
        if (const auto* choices = nd->choices())
        {
            for (flatbuffers::uoffset_t c = 0; c < choices->size() && !out.selections.full(); ++c)
            {
                const auto* ch = choices->Get(c);
                if (!ch)
                {
                    continue;
                }
                auto targetIt = nodeIdMap.find(ch->next_node());
                Dialogue* target = (targetIt != nodeIdMap.end()) ? targetIt->second : nullptr;
                out.selections.push_back(
                    DialogueSelection{ch->label() ? ch->label()->str() : "", ch->selected(), target});
            }
        }
    }

    auto startIt = nodeIdMap.find(graph->start_node());
    startNode = (startIt != nodeIdMap.end()) ? startIt->second : (nodes.empty() ? nullptr : &nodes[0]);
    return startNode != nullptr;
}

} // namespace p3d::db
