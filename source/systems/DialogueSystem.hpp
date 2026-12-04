#pragma once

#include "dialogueTypes_generated.h"

#include <cstdint>
#include <entt/entt.hpp>
#include <string>
#include <vector>

namespace p3d
{

struct DialogueContext
{
    bool active = false;
    std::vector<std::uint8_t> buffer;
    const Types::DialogueGraph* graph = nullptr;
    const Types::DialogueNodeDef* currentNode = nullptr;

    std::string speakerText;
    std::string bodyText;
    std::vector<std::string> choiceLabels;
    std::vector<std::int32_t> choiceTargets;
    bool showingChoices = false;
};

/**
 * @brief Starts a data-driven dialogue graph from a compiled FlatBuffers .bin file on FAT.
 */
bool startDialogue(entt::registry& registry, const std::string& binPath);

/**
 * @brief Ends the active dialogue and hides the dialogue UI screen.
 */
void endDialogue(entt::registry& registry);

/**
 * @brief Returns true if dialogue is currently active.
 */
bool isDialogueActive(const entt::registry& registry);

/**
 * @brief Aegis 2 ECS dialogue system: advances nodes, drives UITextBox & UIList choice widgets.
 */
void dialogueSystem(entt::registry& registry);

} // namespace p3d
