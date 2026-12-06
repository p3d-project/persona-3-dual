#pragma once

#include "dialogueTypes_generated.h"
#include "types/types.hpp"
#include "uiAnimation/UIAnimationHandle.hpp"

#include <cstdint>
#include <entt/entt.hpp>
#include <string>
#include <vector>

namespace p3d
{

enum class DialoguePhase
{
    Inactive = 0,
    Opening,
    Active,
    Closing,
};

struct DialogueContext
{
    entt::registry* reg = nullptr;
    bool active = false;
    DialoguePhase phase = DialoguePhase::Inactive;

    std::vector<std::uint8_t> buffer;
    const Types::DialogueGraph* graph = nullptr;
    const Types::DialogueNodeDef* currentNode = nullptr;
    std::int32_t currentBustId = -1;

    std::string speakerText;
    std::string bodyText;
    std::vector<std::string> choiceLabels;
    std::vector<std::int32_t> choiceTargets;
    bool showingChoices = false;

    ae::q20_12_t panelOffsetY{0};
    UIAnimationHandle panelHandle;
};

/**
 * @brief Starts a data-driven dialogue graph from a compiled FlatBuffers .bin file on FAT.
 */
bool startDialogue(entt::registry& registry, const std::string& binPath);

/**
 * @brief Ends the active dialogue immediately (for scene unloads / abrupt teardown).
 */
void endDialogue(entt::registry& registry);

/**
 * @brief Returns true if dialogue is currently active (including open/close slide animations).
 */
bool isDialogueActive(const entt::registry& registry);

/**
 * @brief Aegis 2 ECS dialogue system: animates box slide, drives busts, text, and choice widgets.
 */
void dialogueSystem(entt::registry& registry);

} // namespace p3d
