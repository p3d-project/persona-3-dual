#include <memory>
#include <string>

#include "core/globals.hpp"
#include "core/logger.hpp"
#include "core/timer.hpp"
#include <fat.h>
#include <maxmod9.h>
#include <nds.h>

extern "C"
{
#include "soundbank_bin.h"
}

// states
#include "views/BaseView.hpp"
#include "views/DisclaimerView.hpp"
#include "views/IntroView.hpp"
#include "views/IwatodaiDormView.hpp"
#include "views/IwatodaiStreetsView.hpp"
#include "views/MainMenuView.hpp"
#include "views/PaulowniaMallView.hpp"
#include "views/SignContractView.hpp"
#include "views/StationView.hpp"
#include "views/VideoView.hpp"

// DBs
#include "battleActions/armours/ArmourDb.hpp"
#include "battleActions/enemies/EnemyProfileDb.hpp"
#include "battleActions/party/CharacterProfileDb.hpp"
#include "battleActions/personas/PersonaDb.hpp"
#include "battleActions/shoes/ShoeDb.hpp"
#include "battleActions/skills/SkillDb.hpp"
#include "battleActions/weapons/WeaponDb.hpp"
#include "data/AssetDb.hpp"

// Aegis Engine 2 ECS registry & player entity
entt::registry registry;
entt::entity player = entt::null;

// variables
volatile int32_t frame = 0;
volatile u32 systemKeysDown = 0;
volatile u32 systemKeysHeld = 0;
std::string fatBasePath = "fat:/data/";
Save saveData;
ViewState nextView = ViewState::DEFAULT;

std::unique_ptr<BaseView> currentView;

void switchView(BaseView* newView, const char* viewName = nullptr)
{
    if (newView == nullptr)
    {
        logMessage(LogSeverity::ERROR, "Called with null newView");
        return;
    }

    if (viewName != nullptr)
    {
        logMessage(LogSeverity::DEBUG, std::string("Switching view to ") + viewName);
    }
    else
    {
        logMessage(LogSeverity::DEBUG, "Switching view");
    }

    // cleanup any existing view
    if (currentView != nullptr)
    {
        setBrightness(3, -16);
        currentView->cleanup();
    }

    // load new view
    currentView.reset(newView);
    if (currentView != nullptr)
    {
        currentView->init();
        currentView->startFadeIn();
    }
}

// fn for the interrupt
void vblank()
{
    frame = frame + 1;
}

// TODO: add doxyen docs
void ndsPollInputCallback()
{
    scanKeys();
    systemKeysDown = keysDown();
    systemKeysHeld = keysHeld();
}

int main(int argc, char* argv[])
{
    irqSet(IRQ_VBLANK, vblank);
    consoleDebugInit(DebugDevice_NOCASH);

    // initialize DLDI/FAT
    if (!fatInitDefault())
    {
        // manual error message, since logger filepath has not been fetched yet
        consoleDemoInit();
        std::fprintf(stderr,
                     "FAT initialization failed!\nPlease ensure the data folder or sdcard.img is accessible depending "
                     "on your platform.");
        while (1)
        {
            swiWaitForVBlank();
        }
    }

    // dynamically resolve runtime path using argv[0]
    if (argc > 0 && argv[0] != nullptr)
    {
        std::string execPath(argv[0]);
        size_t lastSlash = execPath.find_last_of('/');

        if (lastSlash != std::string::npos)
        {
            fatBasePath = execPath.substr(0, lastSlash + 1) + "data/";
        }
    }

    setLogBasePath(fatBasePath);
    setLogFrameSource(&frame);
    setTimerFrameSource(&frame);
    aegis::io::setBasePath(fatBasePath);

    clearLog();

    // load data-driven asset DB (audio, sprites, environments) from FAT
    p3d::db::loadAssetsDb(registry, fatBasePath + "db/assets_db.bin");

    // setup db's. DO NOT CHANGE order
    WeaponDb::initialize();
    SkillDb::initialize();
    ArmourDb::initialize();
    ShoeDb::initialize();
    PersonaDb::initialize();
    EnemyProfileDb::initialize();
    CharacterProfileDb::initialize();

    // setup globals
    Globals::enableDebugPrint = false;
    Globals::enableBillboards = true;
    Globals::enableCharacterAnim = true;
    Globals::isPauseMenuActive = false;

    // seed random using DS hardware timer
    TIMER0_CR = TIMER_ENABLE | TIMER_DIV_1;
    srand(TIMER0_DATA);

    // initialize engine systems
    aegis::audio::init(registry, (mm_addr)soundbank_bin);
    getBattleSystem().init();
    getCameraSystem().init();
    getUISystem().init();
    logMessage(LogSeverity::DEBUG, "Engine systems initialized successfully");

    // set up initial game state
    // create entity
    player = registry.create();

    // load save data
    aegis::save::readSave(&saveData, gameVersion);

    // Default is DisclaimerView
    switchView(new DisclaimerView(), "DisclaimerView");

    // TODO: set to constant tied to VBlank
    const ae::q20_12_t dt = ae::math::div(ae::q20_12_t{1}, ae::q20_12_t{60});

    while (1)
    {
        swiWaitForVBlank();

        // Poll Input -> Update Systems -> Update Components
        ndsPollInputCallback();

        audioSystem(registry);
        cameraSystem(registry);
        if (getBattleSystem().active)
        {
            getBattleSystem().update(dt);
        }
        if (getUISystem().active)
        {
            getUISystem().update(dt);
        }

        for (auto [entity, text] : registry.view<TextComponent>().each())
        {
            if (text.active)
            {
                text.update(dt);
            }
        }
        for (auto [entity, model] : registry.view<ModelComponent>().each())
        {
            if (model.active)
            {
                model.update(dt);
            }
        }
        for (auto [entity, anim] : registry.view<UIAnimationComponent>().each())
        {
            if (anim.active)
            {
                anim.update(dt);
            }
        }
        for (auto [entity, dialogue] : registry.view<DialogueComponent>().each())
        {
            if (dialogue.active)
            {
                dialogue.update(dt);
            }
        }
        for (auto [entity, movement] : registry.view<MovementComponent>().each())
        {
            if (movement.active)
            {
                movement.update(dt, systemKeysHeld, &getCameraSystem(), Globals::enableCharacterAnim);
            }
        }

        // check state of currentView
        if (currentView != nullptr)
        {
            currentView->updateFadeIn();
            ViewState nextState;
            if (nextView != ViewState::DEFAULT)
            {
                nextState = nextView;
                nextView = ViewState::DEFAULT;
            }
            else
            {
                nextState = currentView->update();
            }

            switch (nextState)
            {
            case ViewState::INTRO:
            {
                switchView(new IntroView(), "IntroView");
                break;
            }

            case ViewState::MAIN_MENU:
            {
                switchView(new MainMenuView(), "MainMenuView");
                break;
            }

            case ViewState::IWATODAI_DORM:
            {
                switchView(new IwatodaiDormView(), "IwatodaiDormView");
                break;
            }

            case ViewState::IWATODAI_STREETS:
            {
                switchView(new IwatodaiStreetsView(), "IwatodaiStreetsView");
                break;
            }

            case ViewState::DISCLAIMER:
            {
                switchView(new DisclaimerView(), "DisclaimerView");
                break;
            }

            case ViewState::INTRO_VIDEO:
            {
                switchView(new VideoView("intro.vid", ViewState::INTRO), "VideoView (intro.vid)");
                break;
            }

            case ViewState::CUTSCENE_1:
            {
                switchView(new VideoView("cutscene-1.vid", ViewState::SIGN_CONTRACT), "VideoView (cutscene-1.vid)");
                break;
            }

            case ViewState::SIGN_CONTRACT:
            {
                switchView(new SignContractView(), "SignContractView");
                break;
            }

            case ViewState::CUTSCENE_2:
            {
                switchView(new VideoView("cutscene-2.vid", ViewState::IWATODAI_DORM), "VideoView (cutscene-2.vid)");
                break;
            }

            case ViewState::STATION:
            {
                switchView(new StationView(), "StationView");
                break;
            }

            case ViewState::PAULOWNIA_MALL:
            {
                switchView(new PaulowniaMallView(), "PaulowniaMallView");
                break;
            }

            default:
            {
                break;
            }
            }
        }

        bgUpdate();
        oamUpdate(&oamMain);
    }

    getBattleSystem().shutdown();
    getCameraSystem().shutdown();
    getUISystem().shutdown();
    aegis::audio::shutdown(registry);

    return 0;
}
