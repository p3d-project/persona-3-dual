/**
 * @file    main.cpp
 * @brief   Persona 3 Dual cross-platform entry point and deterministic ECS main loop.
 * @author  Taha Rashid (TheBossT910 / thebosst)
 */

#include <cstdio>
#include <string>

#include "core/Globals.hpp"
#include "core/Logger.hpp"
#include "core/Timer.hpp"
#include "hal/Input.hpp"
#include "hal/System.hpp"

#ifdef AE_PLATFORM_NDS
extern "C"
{
#include "soundbank_bin.h"
}
#endif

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

// Aegis Engine 2 ECS registry
entt::registry registry;

// Hardware / runtime globals
volatile int32_t frame = 0;
volatile uint32_t systemKeysDown = 0;
volatile uint32_t systemKeysHeld = 0;
std::string fatBasePath = "fat:/data/";
Save saveData;

namespace
{
/**
 * @brief Per-frame deterministic ECS tick invoked by the platform HAL main loop.
 * @param userData Pointer to the fixed-timestep delta time (`ae::q20_12_t`).
 */
void gameFrameTick(void* userData)
{
    const ae::q20_12_t dt = *static_cast<const ae::q20_12_t*>(userData);
    frame = *aegis::hal::frameCounter();

    aegis::hal::pollInput();
    systemKeysDown = aegis::hal::keysDown();
    systemKeysHeld = aegis::hal::keysHeld();

    auto& uiCtx = getOrCreateUIContext(registry);
    uiCtx.keysDown = systemKeysDown;
    uiCtx.keysHeld = systemKeysHeld;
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
}
} // namespace

/**
 * @brief Cross-platform application entry point initializing HAL, databases, audio, and the ECS loop.
 * @param argc Argument count passed by the loader.
 * @param argv Argument vector (argv[0] is used to derive the data directory when available).
 * @return Exit status code (0 on shutdown).
 */
int main(int argc, char* argv[])
{
    if (!aegis::hal::initSystem(argc, argv, fatBasePath))
    {
#ifdef AE_PLATFORM_NDS
        aegis::hal::fatalError("FAT initialization failed!\nPlease ensure sdcard.img or your SD card is accessible.");
#else
        aegis::hal::fatalError("SDL3 platform initialization failed!\nCheck video/graphics driver and data folder.");
#endif
        return 1;
    }

    setLogBasePath(fatBasePath);
    setLogFrameSource(aegis::hal::frameCounter());
    setTimerFrameSource(aegis::hal::frameCounter());
    aegis::io::setBasePath(fatBasePath);
    clearLog();

    // Load data-driven FlatBuffers DBs
    p3d::db::loadAssetsDb(registry, fatBasePath + "db/assets_db.bin");
    p3d::db::loadBattleDb(registry, fatBasePath + "db/battle_db.bin");

    Globals::enableDebugPrint = false;
    Globals::enableBillboards = true;
    Globals::enableCharacterAnim = true;

    // Initialize Aegis Engine 2 systems & P3D domain hooks
#ifdef AE_PLATFORM_NDS
    aegis::audio::init(registry, soundbank_bin);
#else
    aegis::audio::init(registry, nullptr);
#endif
    getCameraSystem().init();
    p3d::initGameFlow(registry);
    aegis::save::readSave(&saveData, gameVersion);

    // Boot into Aegis Engine 2 data-driven initial scene
    requestSceneTransition(registry, "scenes/disclaimer.bin");

    ae::q20_12_t dt = ae::math::div(ae::q20_12_t{1}, ae::q20_12_t{60});
    aegis::hal::runMainLoop(gameFrameTick, &dt);

    shutdownSceneHardware(registry);
    getCameraSystem().shutdown();
    aegis::audio::shutdown(registry);
    aegis::hal::shutdownSystem();
    return 0;
}
