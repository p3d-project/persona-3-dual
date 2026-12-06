/**
 * @file    P3DAudioTypes.hpp
 * @brief   Defines Persona 3 Dual sound effect enum identifiers.
 * @author  Taha Rashid (TheBossT910 / thebosst)
 */

#pragma once

#include "types/AudioTypes.hpp"

#ifdef AE_PLATFORM_NDS
extern "C"
{
#include "soundbank.h"
}
#else
inline constexpr int SFX_CANCEL = 0;
inline constexpr int SFX_MENU = 1;
inline constexpr int SFX_SELECT = 2;
#endif

/**
 * @brief Persona 3 Dual SFX enum mapping to generated Maxmod soundbank IDs.
 */
enum class SFX
{
    SFX_0 = SFX_CANCEL,
    SFX_1 = SFX_MENU,
    SFX_2 = SFX_SELECT
};
