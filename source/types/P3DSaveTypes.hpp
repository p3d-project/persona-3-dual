/**
 * @file    P3DSaveTypes.hpp
 * @brief   Defines the Persona 3 Dual save file layout.
 * @author  Taha Rashid (TheBossT910 / thebosst)
 */

#pragma once

#include "types/SaveTypes.hpp"

#pragma pack(push, 1)
/**
 * @brief Packed Persona 3 Dual save file layout persisted to FAT storage.
 */
struct Save
{
    SaveHeader header;  ///< Engine save header containing version and checksum metadata.
    char lastName[10];  ///< Protagonist surname (space-padded, non-null-terminated).
    char firstName[10]; ///< Protagonist given name (space-padded, non-null-terminated).
};
#pragma pack(pop)
