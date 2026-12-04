#pragma once

#include "dialogueTypes_generated.h"
#include "types/DialogueTypes.hpp"

#include <cstdint>
#include <cstdlib>
#include <deque>
#include <etl/array.h>
#include <etl/span.h>
#include <string>
#include <unordered_map>
#include <vector>

namespace p3d::db
{

/**
 * @brief Expands UTF-8 dialogue markup tags (e.g. "{color:7}", "{color:reset}")
 *        into TextSystem's binary control sequences ("\xFF\x01<byte>").
 */
inline std::string expandDialogueMarkup(const std::string& input)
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
                if (arg == "reset")
                {
                    out.push_back(static_cast<char>(0xFF));
                }
                else
                {
                    out.push_back(static_cast<char>(std::atoi(arg.c_str()) & 0xFF));
                }
                i = close + 1;
                continue;
            }
        }
        out.push_back(input[i++]);
    }
    return out;
}

/**
 * @brief Owns a loaded FlatBuffers DialogueGraph and its materialized runtime
 *        Dialogue nodes + SpritePayload bust arrays for DialogueComponent.
 */
struct DialogueGraphInstance
{
    std::vector<std::uint8_t> buffer;
    const Types::DialogueGraph* graph = nullptr;

    // Stable-address storage for SpritePayload reference members
    std::deque<Sprite> sprites;
    std::deque<GraphicAsset> graphics;
    std::deque<SpriteRenderState> renderStates;
    std::deque<std::string> assetPaths;

    std::vector<std::vector<SpritePayload>> bustPayloadStorage;
    etl::array<etl::span<SpritePayload>, 10> bustPayloads{};

    std::vector<Dialogue> nodes;
    Dialogue* startNode = nullptr;

    bool load(const std::string& binPath);
    void clear();
};

} // namespace p3d::db
