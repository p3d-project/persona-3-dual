/**
 * @file    SpriteDb.hpp
 * @brief   Declares Persona 3 Dual sprite category enums and filename lookup functions.
 * @author  Gozuken
 */

#pragma once

#include <string>

enum class SpriteType
{
    NONE = 0,
    MOON,
    STATUS,
    SELECTED_OPTION,
    TIME = 5,
    SKILL_SPRITE,
    DIALOGUE,
    BUST,
    CUSTOM,
};

enum class MoonSprite
{
    MOON_0 = 0,
    MOON_1,
    MOON_2,
    MOON_3,
    MOON_4,
    MOON_5,
    MOON_6,
    MOON_7,
    MOON_8,
};

enum class StatusSprite
{
    STATUS_GREAT = 0,
    STATUS_GOOD,
    STATUS_TIRED,
    STATUS_SICK
};

enum class SelectedOptionSprite
{
    SELECTED_OPTION_0 = 0,
    SELECTED_OPTION_1,
    SELECTED_OPTION_2,
    SELECTED_OPTION_3,
};

enum class TimeSprite
{
    AFTER_SCHOOL_0_0 = 0,
    AFTER_SCHOOL_1_0,
    AFTERNOON_0_0,
    AFTERNOON_1_0,
    DAYTIME_0_0,
    DAYTIME_1_0,
    EARLY_MORNING_0_0,
    EARLY_MORNING_1_0,
    LATE_NIGHT_0_0,
    LATE_NIGHT_1_0,
    // TODO: make new lunchtime sprite
    LUNCHTIME_0_0,
    LUNCHTIME_1_0,
    LUNCHTIME_2_0,
    MORNING_0_0,
    MORNING_1_0,
};

enum class SkillSprite
{
    SKILLS_LEVEL = 0
};

enum class DialogueSprite
{
    BLUE_BLOCK = 0,
    WHITE_BLOCK,
    CORNER,
    EDGE,
    CORNER_GREEN,
    EDGE_GREEN
};

enum class BustSprite
{
    TOP_LEFT = 0,
    TOP_RIGHT,
    MIDDLE_LEFT,
    MIDDLE_RIGHT,
    BOTTOM_LEFT,
    BOTTOM_RIGHT,
    EYES_NEUTRAL,
    MOUTH_NEUTRAL,
    HAPPY
};

/**
 * @brief Looks up the asset filename for a sprite category and variant ID in AssetsDb.
 * @param type Sprite category enum value.
 * @param id Variant ID within the sprite category.
 * @return Sprite filename stem, or empty string if not found.
 */
std::string getSpriteFilename(SpriteType type, int id);
