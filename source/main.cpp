/**
 * @file    main.cpp
 * @brief   Persona 3 Dual Nintendo DS entry point and deterministic ECS main loop.
 * @author  Taha Rashid (TheBossT910 / thebosst)
 */

#include <cstdio>
#include <string>

#include "core/Globals.hpp"
#include "core/Logger.hpp"
#include "core/Timer.hpp"
#include <fat.h>
#include <maxmod9.h>
#include <nds.h>

extern "C"
{
#include "soundbank_bin.h"
}

// Data-driven FlatBuffers DBs
#include "data/AssetDb.hpp"
#include "data/BattleDb.hpp"

// Aegis Engine 2 scene & ECS systems + P3D domain systems
#include "Scene.hpp"
#include "components/TextComponent.hpp"
#include "systems/AudioSystem.hpp"
#include "systems/BattleSystem.hpp"
#include "systems/DialogueSystem.hpp"
#include "systems/GameFlowSystem.hpp"
#include "systems/PauseMenuSystem.hpp"
#include "systems/SaveSystem.hpp"
#include "systems/Systems.hpp"
#include "ui/UI.hpp"
#include "utils/IOUtils.hpp"
#include "utils/MathUtils.hpp"
#include "utils/TextUtils.hpp"

namespace
{
constexpr uint16_t ndsRgb(uint8_t r, uint8_t g, uint8_t b)
{
    return static_cast<uint16_t>((r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10) | BIT(15));
}

constexpr uint16_t kP3dAccentPalette[2] = {
    ndsRgb(0, 202, 105), // Dual Green   (TextColor::ACCENT_1, slot 237)
    ndsRgb(18, 168, 88), // Dual Green 2 (TextColor::ACCENT_2, slot 238)
};
} // namespace

// Aegis Engine 2 ECS registry
static entt::registry registry;

// Hardware / runtime globals
volatile int32_t frame = 0;
Save saveData;

/**
 * @brief VBlank interrupt handler incrementing the global frame counter.
 */
void vblank()
{
    frame = frame + 1;
}

/**
 * @brief Nintendo DS application entry point initializing FAT, databases, audio, and the ECS loop.
 * @param argc Argument count passed by the loader.
 * @param argv Argument vector (argv[0] is used to derive the data directory when available).
 * @return Exit status code (0 on shutdown).
 */
int main(int argc, char* argv[])
{
    irqSet(IRQ_VBLANK, vblank);
    irqEnable(IRQ_VBLANK);
    consoleDebugInit(DebugDevice_NOCASH);

    if (!fatInitDefault())
    {
        consoleDemoInit();
        std::fprintf(stderr, "FAT initialization failed!\nPlease ensure the data folder or sdcard.img is accessible.");
        while (1)
        {
            swiWaitForVBlank();
        }
    }

    std::string basePath = "fat:/data/";
    if (argc > 0 && argv[0] != nullptr)
    {
        std::string execPath(argv[0]);
        size_t lastSlash = execPath.find_last_of('/');
        if (lastSlash != std::string::npos)
        {
            basePath = execPath.substr(0, lastSlash + 1) + "data/";
        }
    }

    setLogBasePath(basePath);
    setLogFrameSource(&frame);
    setTimerFrameSource(&frame);
    aegis::io::setBasePath(basePath);
    clearLog();

    // Register Persona 3 Dual accent palette slots (Dual Green / Dual Green 2)
    aegis::text::registerDefaultPalette(kP3dAccentPalette, 2, static_cast<uint8_t>(TextColor::ACCENT_1));

    // Load data-driven FlatBuffers DBs from FAT
    p3d::db::loadAssetsDb(registry, aegis::io::getBasePath() + "db/assets_db.bin");
    p3d::db::loadBattleDb(registry, aegis::io::getBasePath() + "db/battle_db.bin");

    TIMER0_CR = TIMER_ENABLE | TIMER_DIV_1;
    srand(TIMER0_DATA);

    // Initialize Aegis Engine 2 systems & P3D domain hooks
    aegis::audio::init(registry, (mm_addr)soundbank_bin);
    getCameraSystem(registry).init();
    p3d::initGameFlow(registry);
    aegis::save::readSave(&saveData, gameVersion);

    // Boot into Aegis Engine 2 data-driven initial scene on FAT
    requestSceneTransition(registry, "scenes/disclaimer.bin");

    const ae::q20_12_t dt = ae::math::div(ae::q20_12_t{1}, ae::q20_12_t{60});

    while (1)
    {
        swiWaitForVBlank();
        scanKeys();

        auto& uiCtx = getOrCreateUIContext(registry);
        uiCtx.keysDown = keysDown();
        uiCtx.keysHeld = keysHeld();
        uiCtx.keysConsumed = 0;
        uiCtx.dt = dt;

        // Deterministic Aegis Engine 2 ECS system loop
        audioSystem(registry);
        cameraSystem(registry);
        p3d::dialogueSystem(registry);
        p3d::battleSystem(registry);
        p3d::pauseMenuSystem(registry);
        uiSystem(registry);
        sceneSystem(registry);
        p3d::gameFlowSystem(registry);

        for (auto [entity, text] : registry.view<TextComponent>().each())
        {
            if (text.active)
            {
                text.update(dt);
            }
        }

        bgUpdate();
        oamUpdate(&oamMain);
        oamUpdate(&oamSub);
    }

    shutdownSceneHardware(registry);
    getCameraSystem(registry).shutdown();
    aegis::audio::shutdown(registry);
    return 0;
}
