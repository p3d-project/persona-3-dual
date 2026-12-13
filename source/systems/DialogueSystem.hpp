/**
 * @file    DialogueSystem.hpp
 * @brief   Declares the ECS dialogue system, graph state, and box slide phases.
 * @author  Taha Rashid (TheBossT910 / thebosst)
 */

#pragma once

#include "dialogueTypes_generated.h"
#include "types/Types.hpp"
#include "uiAnimation/UIAnimationHandle.hpp"

#include <cstdint>
#include <entt/entt.hpp>
#include <etl/string.h>
#include <etl/vector.h>
#include <string>
#include <vector>

namespace p3d
{

inline constexpr std::size_t MAX_DIALOGUE_CHOICES = 8;

/**
 * @brief Lifecycle phase of the dialogue overlay.
 */
enum class DialoguePhase : uint8_t
{
    INACTIVE = 0,
    OPENING,
    ACTIVE,
    CLOSING,
};

/**
 * @brief ECS context (stored in registry.ctx()) holding active dialogue graph state.
 */
struct DialogueContext
{
    entt::registry* reg = nullptr;
    bool active = false;
    DialoguePhase phase = DialoguePhase::INACTIVE;

    std::vector<uint8_t> buffer; ///< Load-time FlatBuffers backing buffer.
    const Types::DialogueGraph* graph = nullptr;
    const Types::DialogueNodeDef* currentNode = nullptr;
    int32_t currentBustId = -1;

    etl::string<32> speakerText;
    etl::string<256> bodyText;
    etl::vector<etl::string<64>, MAX_DIALOGUE_CHOICES> choiceLabels;
    etl::vector<int32_t, MAX_DIALOGUE_CHOICES> choiceTargets;
    bool showingChoices = false;

    ae::q20_12_t panelOffsetY{0};
    UIAnimationHandle panelHandle;

    /**
     * @brief UIList selection callback invoked when the player chooses a dialogue branch.
     * @param selected Index of the chosen dialogue option.
     */
    void onChoiceSelect(int selected);
};

/**
 * @brief Starts a data-driven dialogue graph from a compiled FlatBuffers .bin file on FAT.
 * @param registry Active EnTT registry.
 * @param binPath Full path to the compiled dialogue graph binary.
 * @return True if the dialogue graph loaded and started successfully.
 */
bool startDialogue(entt::registry& registry, const std::string& binPath);

/**
 * @brief Ends the active dialogue immediately and restores the overworld HUD.
 * @param registry Active EnTT registry.
 */
void endDialogue(entt::registry& registry);

/**
 * @brief Returns true if dialogue is currently active (including open/close slide animations).
 * @param registry Active EnTT registry.
 * @return True if dialogue is active.
 */
bool isDialogueActive(const entt::registry& registry);

/**
 * @brief Animates the dialogue box slide, drives character busts, typewriter text, and choice widgets.
 * @param registry Active EnTT registry.
 */
void dialogueSystem(entt::registry& registry);

} // namespace p3d
