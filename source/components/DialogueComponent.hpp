/**
 * @file DialogueComponent.hpp
 * @brief Orchestrates dialogue display & branching logic.
 * @author Taha Rashid (TheBossT910 / thebosst)
 */

#pragma once

#include "components/TextComponent.hpp"
#include "components/screens/DialogueScreen.hpp"
#include "types/DialogueTypes.hpp"
#include "types/types.hpp"

class DialogueComponent
{
  public:
    bool active = false;

    bool isActive() const
    {
        return active;
    }

    void init();

    void destroy();

    /**
     * @brief Core update loop that renders & advances through dialogue
     *
     * @param dt Fixed-point delta time passed from the aegis engine loop (currently unused).
     */
    void update(ae::q20_12_t /*dt*/);

    /**
     * @brief Configure the dialogue system
     *
     * Required to call before calling start().
     *
     * @param config The struct containing the dialogue configuration to apply.
     */
    void configureDialogue(const DialogueConfig& config);

    /**
     * @brief Start the currently loaded dialogue
     *
     * @note Dialogue must be set by configureDialogue() before start() can be called
     *
     * @param firstLine the first dialogue line
     */
    void start(Dialogue* firstLine);

    /**
     * @brief End the dialogue display
     */
    void end();

  private:
    /**
     * @brief Transition to a new Dialogue node and reset animation state
     *
     * Commonly used when decidiing what dialogue to display after a DialogueSelection
     *
     * @param Pointer to the next Dialogue
     */
    void advanceTo(Dialogue* next);

    /**
     * @brief Animate in the dialogue text on appear
     */
    void renderAnimFrame();

    /**
     * @brief Handle input while the line is still being displayed
     *
     * Finishes revealing the current page, or advances to the next page if the current one is full.
     *
     * @return true if input was consumed to finish revealing the current page or advance to the next page;
     *         false if the line is fully displayed.
     */
    bool skipOrContinueText();

    /**
     * @brief Display the DialogueSelection options
     */
    void renderOptions();

    Dialogue* current = nullptr;
    int optionCount = 0;
    int selectedOption = 0;
    bool doRenderOptions = false;

    /// track the currently loaded bust
    bool renderBust = true;
    bool opening = false;
    bool closing = false;

    u32 prevKeys = 0;

    TextComponent* text;
    TextComponent* textAlt;
    DialogueScreen* screen;
};
