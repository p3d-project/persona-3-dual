/**
 * @file    P3DSaveTypes.hpp
 * @brief   Defines the Persona 3 Dual save file layout.
 * @author  Taha Rashid (TheBossT910 / thebosst)
 */

#pragma once

#include "types/SaveTypes.hpp"

struct Save
{
    SaveHeader header;
    char lastName[10];
    char firstName[10];
} __attribute__((packed));
