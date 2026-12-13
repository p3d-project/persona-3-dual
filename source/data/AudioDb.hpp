/**
 * @file    AudioDb.hpp
 * @brief   Declares Persona 3 Dual music category enums and audio database lookup functions.
 * @author  Taha Rashid (TheBossT910 / thebosst)
 */

#pragma once
#include "types/Types.hpp"
#include <entt/entt.hpp>
#include <string>

enum class AudioType
{
    NONE = 0,
    BATTLE,
    LOCATION,
    MENU,
    OTHER,
    CUSTOM,
};

enum class BattleAudio
{
    MASS_DESTRUCTION = 0,
};

enum class LocationAudio
{
    IWATODAI_DORM = 0,
    SUMMER_BOUND,
    COLOR_YOUR_NIGHT,
    PAULOWNIA_MALL,
};

enum class MenuAudio
{
    MISTIC = 0,
    TIGHTROPE,
    ARIA_OF_THE_SOUL,
};

enum class OtherAudio
{
    AFTER_THE_BATTLE = 0,
    BECAUSE_I_WILL_PROTECT_YOU,
    CLUB_ESCAPADE_NOUVEAU_METALMOTH_REMIX,
    PEACE,
    WANT_TO_BE_CLOSE,
};

/**
 * @brief Get the audio file path.
 *
 * @param registry Active EnTT registry holding AssetsDbContext.
 * @param type The AudioType category to look up.
 * @param id The specific track ID within the category.
 * @return Full path to the .qoa audio file, or empty string if not found.
 */
std::string getAudioFilepath(const entt::registry& registry, AudioType type, int id);

/**
 * @brief Get the loop start time.
 *
 * @param registry Active EnTT registry holding AssetsDbContext.
 * @param type The AudioType category to look up.
 * @param id The specific track ID within the category.
 * @return Loop start time in Q20.12 fixed-point seconds (0 if not found).
 */
ae::q20_12_t getLoopStart(const entt::registry& registry, AudioType type, int id);

/**
 * @brief Get the loop end time.
 *
 * @param registry Active EnTT registry holding AssetsDbContext.
 * @param type The AudioType category to look up.
 * @param id The specific track ID within the category.
 * @return Loop end time in Q20.12 fixed-point seconds (-1 if not found).
 */
ae::q20_12_t getLoopEnd(const entt::registry& registry, AudioType type, int id);
