/**
 * @file    P3DTileTypes.hpp
 * @brief   Defines Persona 3 Dual overworld interaction tile identifiers.
 * @author  Taha Rashid (TheBossT910 / thebosst)
 */

#pragma once

#include "types/MovementTypes.hpp"

namespace P3DTile
{
// characters (party)
constexpr TileType C_MC = static_cast<TileType>(600);
constexpr TileType C_YU = static_cast<TileType>(601);
constexpr TileType C_JU = static_cast<TileType>(602);
constexpr TileType C_AK = static_cast<TileType>(603);
constexpr TileType C_MI = static_cast<TileType>(604);
constexpr TileType C_FU = static_cast<TileType>(605);
constexpr TileType C_AE = static_cast<TileType>(606);
constexpr TileType C_KO = static_cast<TileType>(607);
constexpr TileType C_KE = static_cast<TileType>(608);
constexpr TileType C_SH = static_cast<TileType>(609);

// enemies (shadows)
constexpr TileType SHD_W = static_cast<TileType>(800);
constexpr TileType SHD_M = static_cast<TileType>(801);
constexpr TileType SHD_S = static_cast<TileType>(802);
} // namespace P3DTile
