/**
 * @file    P3DAudioTypes.hpp
 * @brief   Defines Persona 3 Dual sound effect enum identifiers.
 * @author  Taha Rashid (TheBossT910 / thebosst)
 */

#pragma once

#include "types/AudioTypes.hpp"

extern "C"
{
#include "soundbank.h"
}

/**
 * @brief Persona 3 Dual SFX enum mapping to generated Maxmod soundbank IDs
 */
enum class SFX
{
    SFX_0 = SFX_CANCEL,
    SFX_1 = SFX_MENU,
    SFX_2 = SFX_SELECT
};
