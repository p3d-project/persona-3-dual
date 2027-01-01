#pragma once
#include <cstdint>
#include <cstdio>
#include <p3d-qoa>

extern "C"
{
#include "soundbank.h"
}

/**
 * @brief QOA audio stream data
 */
struct QoaPlayDesc
{
    qoa_desc info;
    FILE* file;
    uint32_t firstFramePos;
    uint32_t samplePos;

    uint32_t bufferLen;
    uint8_t* buffer;

    uint32_t sampleDataPos;
    uint32_t sampleDataLen;
    short* sampleData;
};

/**
 * @brief SFX wrapper enums
 */
enum class SFX
{
    CANCEL = SFX_CANCEL,
    NAVIGATION = SFX_NAVIGATION,
    SELECT = SFX_SELECT,
    MENU_OPEN = SFX_MENU_OPEN,
    MENU_CLOSE = SFX_MENU_CLOSE
};
