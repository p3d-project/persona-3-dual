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
#ifndef SFX_CANCEL
#define SFX_CANCEL 0
#endif
#ifndef SFX_MENU
#define SFX_MENU 1
#endif
#ifndef SFX_SELECT
#define SFX_SELECT 2
#endif
#endif

/**
 * @brief Persona 3 Dual SFX enum mapping to generated Maxmod soundbank IDs
 */
enum class SFX
{
    SFX_0 = SFX_CANCEL,
    SFX_1 = SFX_MENU,
    SFX_2 = SFX_SELECT
};
