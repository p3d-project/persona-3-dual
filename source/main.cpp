/**
 * @file    main.cpp
 * @brief   Persona 3 Dual cross-platform entry point and deterministic ECS main loop.
 * @author  Taha Rashid (TheBossT910 / thebosst)
 */

#ifdef AE_PLATFORM_NDS
extern "C"
{
#include "soundbank_bin.h"
}
#endif

#include "Engine.hpp"
#include "Scene.hpp"
#include "core/Globals.hpp"
#include "data/AssetDb.hpp"
#include "data/BattleDb.hpp"
#include "hal/System.hpp"
#include "systems/BattleSystem.hpp"
#include "systems/DialogueSystem.hpp"
#include "systems/GameFlowSystem.hpp"
#include "systems/PauseMenuSystem.hpp"
#include "systems/SaveSystem.hpp"
#include "utils/TextUtils.hpp"

// Runtime globals
volatile int32_t frame = 0;
Save saveData;

namespace
{
constexpr uint16_t ndsRgb(uint8_t r, uint8_t g, uint8_t b)
{
    return static_cast<uint16_t>((r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10) | (1u << 15));
}

constexpr uint16_t P3D_ACCENT_PALETTE[2] = {
    ndsRgb(0, 202, 105), // Dual Green   (TextColor::ACCENT_1, slot 237)
    ndsRgb(18, 168, 88), // Dual Green 2 (TextColor::ACCENT_2, slot 238)
};

aegis::Engine* gActiveEngine = nullptr;

void onGameUpdate(entt::registry& registry, ae::q20_12_t)
{
    if (gActiveEngine != nullptr)
    {
        frame = gActiveEngine->frameCount();
    }
    p3d::dialogueSystem(registry);
    p3d::battleSystem(registry);
    p3d::pauseMenuSystem(registry);
}

void onPostScene(entt::registry& registry, ae::q20_12_t)
{
    p3d::gameFlowSystem(registry);
}
} // namespace

/**
 * @brief Cross-platform application entry point initializing Aegis Engine, game DBs, and the ECS loop.
 * @param argc Argument count passed by the loader.
 * @param argv Argument vector (argv[0] is used to derive the data directory when available).
 * @return Exit status code (0 on shutdown).
 */
int main(int argc, char* argv[])
{
    aegis::EngineConfig config{};
#ifdef AE_PLATFORM_NDS
    config.soundbankBin = soundbank_bin;
#endif

    aegis::Engine engine(argc, argv, config);
    if (!engine.isReady())
    {
#ifdef AE_PLATFORM_NDS
        aegis::hal::fatalError("FAT initialization failed!\nPlease ensure sdcard.img or your SD card is accessible.");
#else
        aegis::hal::fatalError("SDL3 platform initialization failed!\nCheck video/graphics driver and data folder.");
#endif
        return 1;
    }

    gActiveEngine = &engine;
    auto& registry = engine.registry();

    // Register Persona 3 Dual accent palette slots (Dual Green / Dual Green 2)
    aegis::text::registerDefaultPalette(P3D_ACCENT_PALETTE, 2, static_cast<uint8_t>(TextColor::ACCENT_1));

    // Load data-driven FlatBuffers DBs
    p3d::db::loadAssetsDb(registry, engine.dataBasePath() + "db/assets_db.bin");
    p3d::db::loadBattleDb(registry, engine.dataBasePath() + "db/battle_db.bin");

    // Initialize P3D domain hooks and save data
    p3d::initGameFlow(registry);
    aegis::save::readSave(&saveData, GAME_VERSION);

    // Boot into Aegis Engine 2 data-driven initial scene
    requestSceneTransition(registry, "scenes/disclaimer.bin");

    aegis::FrameHooks hooks{};
    hooks.onUpdate = aegis::FrameHooks::Callback::create<onGameUpdate>();
    hooks.onPostScene = aegis::FrameHooks::Callback::create<onPostScene>();
    engine.run(hooks);

    gActiveEngine = nullptr;
    return 0;
}
