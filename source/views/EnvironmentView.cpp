#include "EnvironmentView.hpp"
#include "core/globals.hpp"
#include "core/logger.hpp"
#include "models/makoto.hpp"
#include "systems/BattleSystem.hpp"

#include <nds.h>
#include <string>

namespace
{
/**
 * @brief Strips the compiled ".img.bin" suffix from a texture filename to
 *        recover the base name expected by loadGrit.
 *
 * environmentDb.cpp stores the *compiled* texture filename, e.g.
 * "f007_002wall01.img.bin", but loadGrit wants the .grit base name instead
 * (e.g. "f007_002wall01").
 *
 * @param compiledFileName The compiled texture filename as stored in the
 *                          environment database (e.g. "name.img.bin").
 * @return The same name with a trailing ".img.bin" suffix removed, or the
 *         name unchanged if it does not end with that suffix.
 */
std::string gritBaseName(const char* compiledFileName)
{
    std::string name(compiledFileName);
    static const std::string suffix = ".img.bin";
    if (name.size() > suffix.size() && name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0)
    {
        name.erase(name.size() - suffix.size());
    }
    return name;
}
} // namespace

// -------------------------------------------------
// Models

const unsigned int* EnvironmentView::loadBitmap(const std::string& path, GraphicAsset& asset)
{
    asset = graphics->loadGraphic(path);
    return reinterpret_cast<const unsigned int*>(asset.tiles);
}

void EnvironmentView::setupModel()
{
    GraphicAsset modelTextures[MODEL_MAKOTO_TEX_COUNT] = {};
    const unsigned int* bitmapsMakoto[MODEL_MAKOTO_TEX_COUNT] = {nullptr};

    const std::string basePath = fatBasePath + "models/makoto/";

    // load textures
    bitmapsMakoto[MODEL_MAKOTO_TEX_MAKOTO_TEXTURE_0] =
        loadBitmap(basePath + "makoto_texture_0", modelTextures[MODEL_MAKOTO_TEX_MAKOTO_TEXTURE_0]);
    bitmapsMakoto[MODEL_MAKOTO_TEX_MAKOTO_TEXTURE_1] =
        loadBitmap(basePath + "makoto_texture_1", modelTextures[MODEL_MAKOTO_TEX_MAKOTO_TEXTURE_1]);
    bitmapsMakoto[MODEL_MAKOTO_TEX_MAKOTO_TEXTURE_2] =
        loadBitmap(basePath + "makoto_texture_2", modelTextures[MODEL_MAKOTO_TEX_MAKOTO_TEXTURE_2]);
    bitmapsMakoto[MODEL_MAKOTO_TEX_MAKOTO_TEXTURE_3] =
        loadBitmap(basePath + "makoto_texture_3", modelTextures[MODEL_MAKOTO_TEX_MAKOTO_TEXTURE_3]);
    bitmapsMakoto[MODEL_MAKOTO_TEX_MAKOTO_TEXTURE_4] =
        loadBitmap(basePath + "makoto_texture_4", modelTextures[MODEL_MAKOTO_TEX_MAKOTO_TEXTURE_4]);

    makoto_loadTextures(*animationCtrl, (const unsigned int**)bitmapsMakoto);

    // unload texture graphics
    graphics->unloadGraphic(modelTextures[MODEL_MAKOTO_TEX_MAKOTO_TEXTURE_0]);
    graphics->unloadGraphic(modelTextures[MODEL_MAKOTO_TEX_MAKOTO_TEXTURE_1]);
    graphics->unloadGraphic(modelTextures[MODEL_MAKOTO_TEX_MAKOTO_TEXTURE_2]);
    graphics->unloadGraphic(modelTextures[MODEL_MAKOTO_TEX_MAKOTO_TEXTURE_3]);
    graphics->unloadGraphic(modelTextures[MODEL_MAKOTO_TEX_MAKOTO_TEXTURE_4]);
}

// -------------------------------------------------
// Environment

void EnvironmentView::setupEnvironment()
{
    GraphicAsset envTextures[MAX_ENVIRONMENT_TEXTURES] = {};
    std::array<const unsigned int*, MAX_ENVIRONMENT_TEXTURES> bitmapsEnv = {nullptr};

    const std::string basePath = fatBasePath + "environments/" + dbEntry->name + "/";

    for (int i = 0; i < dbEntry->textureCount; ++i)
    {
        bitmapsEnv[i] = loadBitmap(basePath + gritBaseName(dbEntry->textures[i].name), envTextures[i]);
    }

    if (!env.load(dbEntry, bitmapsEnv))
    {
        logMessage(LogSeverity::ERROR, "Failed to load environment " + std::string(dbEntry->name));
        textSub->drawText(
            "EnvironmentView: failed to load environment " + std::string(dbEntry->name), 0, 0, TextColor::RED);
    }

    for (int i = 0; i < dbEntry->textureCount; ++i)
    {
        graphics->unloadGraphic(envTextures[i]);
    }
}

// -------------------------------------------------
// Lifecycle

void EnvironmentView::init()
{
    // clearing so nothing from the previous enviorment shows during load
    render.cleanup3DView();

    if (environment == nullptr)
    {
        environment = engine.createEntity();
        graphics = engine.createComponent<GraphicsComponent>();
        text = engine.createComponent<TextComponent>();
        textSub = engine.createComponent<TextComponent>();
        textSubAlt = engine.createComponent<TextComponent>();
        textSubOptions = engine.createComponent<TextComponent>();
        musicCmpt = engine.createComponent<MusicComponent>();
        sfxCmpt = engine.createComponent<SFXComponent>();
        modelCmpt = engine.createComponent<ModelComponent>();

        environment->addComponent(graphics);
        environment->addComponent(text);
        environment->addComponent(textSub);
        environment->addComponent(textSubAlt);
        environment->addComponent(textSubOptions);
        environment->addComponent(musicCmpt);
        environment->addComponent(sfxCmpt);
        environment->addComponent(modelCmpt);

        UISystem::getInstance().setSFXComponent(sfxCmpt);
    }

    if (player != nullptr)
    {
        movement = engine.createComponent<MovementComponent>();
        dialogue = engine.createComponent<DialogueComponent>();

        player->addComponent(movement);
        player->addComponent(dialogue);
    }

    // set modes
    videoSetMode(MODE_5_3D | DISPLAY_BG3_ACTIVE);
    videoSetModeSub(MODE_3_2D | DISPLAY_BG3_ACTIVE | DISPLAY_SPR_ACTIVE);

    // set vram
    vramSetBankA(VRAM_A_TEXTURE_SLOT0); // texture slot 0
    vramSetBankB(VRAM_B_TEXTURE_SLOT1); // texture slot 1

    vramSetBankC(VRAM_C_SUB_BG);
    vramSetBankD(VRAM_D_SUB_SPRITE);
    vramSetBankE(VRAM_E_MAIN_BG);
    vramSetBankH(VRAM_H_SUB_BG_EXT_PALETTE);
    vramSetBankI(VRAM_I_SUB_SPRITE_EXT_PALETTE);
    bgExtPaletteEnableSub();

    View3DConfig default3DConfig{
        settings : GL_ANTIALIAS | GL_TEXTURE_2D | GL_FOG | GL_OUTLINE,
        polyParams : POLY_ALPHA(31) | POLY_CULL_BACK | POLY_FOG,
        outlineColor : RGB15(0, 0, 0),
        fogColor : RGBA(22, 25, 28, 31),
    };
    render.initialize3DView(default3DConfig);

    // Fog - storing these for now
    // glFogColor(22, 25, 28, 31); // daytime blue
    // glFogColor(30, 25, 16, 31);  // evening orange
    // glFogColor(16, 17, 19, 31);  // rainy gray

    dbEntry = getEnvironmentDbEntry();
    if (!dbEntry)
    {
        logMessage(LogSeverity::ERROR, "No EnvironmentDbEntry for this room");
        return;
    }

    // setup sub screen
    // https://mtheall.com/vram.html#SUB=1&T0=1&NT0=512&MB0=2&TB0=1&S0=0&T1=3&NT1=128&MB1=5&TB1=0&T2=1&NT2=512&MB2=3&TB2=3&S2=0&T3=1&NT3=512&MB3=4&TB3=5&S3=0
    bgSharedSub1 = bgInitSub(0, BgType_Text4bpp, BgSize_T_256x256, 0, 1);
    bgSharedSub2 = bgInitSub(2, BgType_Text4bpp, BgSize_T_256x256, 2, 2);
    bgSharedSub3 = bgInitSub(1, BgType_Text4bpp, BgSize_T_256x256, 4, 3);

    dmaFillHalfWords(0, bgGetMapPtr(bgSharedSub1), 2048);
    dmaFillHalfWords(0, bgGetMapPtr(bgSharedSub2), 2048);
    dmaFillHalfWords(0, bgGetMapPtr(bgSharedSub3), 2048);

    // adjust sub screen image and console to sit correctly on each other
    bgSetPriority(bgSharedSub1, 1);
    bgSetPriority(bgSharedSub2, 2);
    bgSetPriority(bgSharedSub3, 3);
    bgUpdate();

    // setup MovementComponent on player entity (room-specific map/tuning, generic call site)
    setupMovement();
    movement->start();

    setupCamera();
    ae::broadcastEvent(Event::ConfigureCamera(camConfig));

    // setup character model (identical across rooms)
    std::string modelPath = fatBasePath + "models/";
    animationCtrl->loadModel((modelPath + "makoto/makoto.bin").c_str());
    setupModel();

    // setup main screen text engine
    int bgText = bgInit(3, BgType_Bmp8, BgSize_B8_256x256, 0, 0);
    textVideoBuffer = (uint16_t*)bgGetGfxPtr(bgText);
    bgSetPriority(bgText, 0); // set text layer on main to be on top of 3D view

    // setup sub screen text engine
    int bgTextSub = bgInitSub(3, BgType_Bmp8, BgSize_B8_256x256, 4, 0);
    textVideoBufferSub = (uint16_t*)bgGetGfxPtr(bgTextSub);
    bgSetPriority(bgTextSub, 0);

    // config text/textSub
    setupText();

    // setup environment geometry/textures (fully generic, data-driven)
    setupEnvironment();

    // setup UI
    // NOTE: bg 0 is the 3D view
    bgMain = {1, 2};
    // NOTE: Setting the first index to anything other than bgSharedSub results in black bg (but sprites still load)
    bgSub = {bgSharedSub1, bgSharedSub2, bgSharedSub3};

    // initialize sub sprite engine with 1D mapping, 128 byte boundry, external palette support
    oamInit(&oamSub, SpriteMapping_1D_128, true);

    // setup UIScreen, UIMenu
    setupUI();

    // setup dialogue
    setupDialogue();

    // setup view phases
    prevPauseState = false;
    prevAlertActive = false;
    prevDialogueState = false;
    prevEnvironmentState = false;
    isBattleMenuActive = false;
    prevBattleState = false;
    phase = ViewPhase::ENVIRONMENT;

    bgSetPriority(0, 2); // set 3D view on main to be behind text layer

    lineSpacing = textSub->getLineSpacing();

    std::string testMeshPath = fatBasePath + "models/makoto.mdl3";
    if (!modelCmpt->loadMesh(&testMeshPath, true))
    {
        logMessage(LogSeverity::ERROR, "Failed to load model mesh: " + testMeshPath);
    }
    modelCmpt->setMovementComponent(movement);
    movement->setAnimatorComponent(modelCmpt->getAnimatorComponent());

    // setup music (room-specific path/loop points)
    setupMusic();

    logMessage(LogSeverity::DEBUG, "EnvironmentView initialized for: " + std::string(dbEntry->name));
}

ViewState EnvironmentView::update()
{
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    bgUpdate();
    oamUpdate(&oamSub);

    if (dialogueScreen != nullptr)
    {
        dialogueScreen->updateAnimation();
    }

    if (pauseMenuScreen != nullptr && (pauseMenuCmpt == nullptr || !pauseMenuCmpt->isAlertDisplayed()))
    {
        pauseMenuScreen->updateAnimation();
    }

    switch (phase)
    {
    case ViewPhase::BATTLE:
    {
        if (!prevBattleState)
        {
            prevBattleState = true;

            ae::broadcastEvent(Event::HideAllScreens{});
            ae::broadcastEvent(Event::ShowMenu{battleMenuCmpt});

            movement->stop();
            ae::broadcastEvent(Event::StopCamera{});

            startBattle();
        }

        if (!BattleSystem::getInstance().isActive() && prevBattleState)
        {
            prevBattleState = false;

            ae::broadcastEvent(Event::HideAllMenus{});
            ae::broadcastEvent(Event::ShowScreen{menuHUDScreen});

            prevEnvironmentState = true;

            movement->start();
            ae::broadcastEvent(Event::StartCamera{});

            phase = ViewPhase::ENVIRONMENT;

            setupMusic();
        }

        break;
    }

    case ViewPhase::PAUSE:
    {
        if (!prevPauseState)
        {
            movement->stop();
            ae::broadcastEvent(Event::StopCamera{});

            prevPauseState = true;

            // ShowMenu clears textSub, so show the screen after it to keep the text displayed
            ae::broadcastEvent(Event::ShowMenu{pauseMenuCmpt});
            ae::broadcastEvent(Event::ShowScreen{pauseMenuScreen});
        }

        const bool alertDisplayed = pauseMenuCmpt->isAlertDisplayed();
        if (alertDisplayed)
        {
            if (!prevAlertActive)
            {
                pauseMenuScreen->cancelAnimation();
                prevAlertActive = true;
            }
        }
        else
        {
            // menu clears textSub when navigating or after an alert closes, so a redraw is required
            if (prevAlertActive || (systemKeysDown & (KEY_A | KEY_B | KEY_UP | KEY_DOWN)))
            {
                prevAlertActive = false;
                pauseMenuScreen->renderText();
            }
        }

        if ((!alertDisplayed && (systemKeysDown & KEY_X)) || pauseMenuCmpt->isClosed)
        {
            prevPauseState = false;
            prevAlertActive = false;
            textSub->clearScreen();
            pauseMenuScreen->cancelAnimation();

            ae::broadcastEvent(Event::HideAllMenus{});

            prevEnvironmentState = false;

            movement->start();
            ae::broadcastEvent(Event::StartCamera{});

            phase = ViewPhase::ENVIRONMENT;
        }

        break;
    }

    case ViewPhase::DIALOGUE:
    {
        bool isActive = dialogue->isActive();

        if (!isActive && !prevDialogueState)
        {
            ae::broadcastEvent(Event::ShowScreen{dialogueScreen});

            movement->stop();
            ae::broadcastEvent(Event::StopCamera{});

            if (dialogueFirstLine != nullptr)
            {
                dialogue->start(dialogueFirstLine);
            }

            prevDialogueState = true;
        }
        else if (!isActive && prevDialogueState)
        {
            ae::broadcastEvent(Event::HideAllScreens{});

            prevDialogueState = false;
            prevEnvironmentState = false;

            movement->start();
            ae::broadcastEvent(Event::StartCamera{});

            phase = ViewPhase::ENVIRONMENT;
        }

        break;
    }

    case ViewPhase::ENVIRONMENT:
    {
        if (!prevEnvironmentState)
        {
            ae::broadcastEvent(Event::ShowScreen{menuHUDScreen});
            prevEnvironmentState = true;
        }

        CharacterPosition charPos = movement->isCharacterAt();
        camPos = CameraSystem::getInstance().getCameraPosition();

        if (systemKeysDown & KEY_X)
        {
            textSub->clearScreen();
            prevEnvironmentState = false;

            movement->stop();
            ae::broadcastEvent(Event::StopCamera{});

            phase = ViewPhase::PAUSE;
            break;
        }

        if (systemKeysDown & KEY_TOUCH)
        {
            touchRead(&touch);

            if (menuHUDScreen->onTouch(&touch) == 1)
            {
                prevEnvironmentState = false;

                movement->stop();
                ae::broadcastEvent(Event::StopCamera{});

                phase = ViewPhase::PAUSE;
                break;
            }
        }

        ViewState tileResult = onTileCheck(movement->isTileAt(), systemKeysDown);

        if (tileResult != ViewState::KEEP_CURRENT)
        {
            movement->stop();
            ae::broadcastEvent(Event::StopCamera{});

            musicCmpt->pauseMusic();
            return tileResult;
        }

        gluLookAtf32(camPos.eye.x.raw_value(),
                     (camPos.eye.y + getCameraYOffset()).raw_value(),
                     camPos.eye.z.raw_value(),
                     camPos.target.x.raw_value(),
                     camPos.target.y.raw_value(),
                     camPos.target.z.raw_value(),
                     camPos.up.x.raw_value(),
                     camPos.up.y.raw_value(),
                     camPos.up.z.raw_value());

        // environment
        glPushMatrix();
        glPolyFmt(POLY_ALPHA(31) | POLY_CULL_BACK | POLY_FOG | POLY_ID(0));
        env.draw();
        env.drawBillboards(Globals::enableBillboards, camPos.eye.x, camPos.eye.y, camPos.eye.z);
        glPopMatrix(1);

        // model
        glPushMatrix();

        glTranslatef32(charPos.x.raw_value(), charPos.y.raw_value(), charPos.z.raw_value());
        glRotateYi(MathManager::getInstance().degreesToCyclicAngle(charPos.facingAngle));
        glPolyFmt(POLY_ALPHA(31) | POLY_CULL_BACK | POLY_FOG | POLY_ID(1));
        animationCtrl->render();
        glPopMatrix(1);

        glFlush(0);

        if (Globals::enableDebugPrint)
        {
            if (frame % 60 == 30) // restricting this 1Hz otherwise it tanks performance
            {
                textSub->clearArea(1, 120, 128, 72);
                char buf[128];
                std::string debugText = "";
                std::sprintf(buf, "Touch x = %04X, %04X\n", touch.rawx, touch.px);
                debugText += buf;
                std::sprintf(buf, "Touch y = %04X, %04X\n", touch.rawy, touch.py);
                debugText += buf;
                std::sprintf(buf,
                             "tile(x,z): %d, %d\n",
                             (int)(MathManager::getInstance().div(charPos.x + dbEntry->worldOffsetX, tileSize)),
                             (int)(MathManager::getInstance().div(charPos.z + dbEntry->worldOffsetZ, tileSize)));
                debugText += buf;
                std::sprintf(buf, "translate(x,z): %d, %d\n", (int)(charPos.x * 100), (int)(charPos.z * 100));
                debugText += buf;
                std::sprintf(buf,
                             "angle(w,c): %d, %d\n",
                             (int)(CameraSystem::getInstance().getAngle() * 100),
                             (int)(charPos.facingAngle * 100));
                debugText += buf;

                // screen height - 5 lines * (size of text in each line + spacing between each line)
                textSub->drawText(debugText, 1, 192 - 5 * (fontSize + lineSpacing), TextColor::RED);
            }
        }

        break;
    }

    default:
    {
        phase = ViewPhase::ENVIRONMENT;
        break;
    }
    }

    animationCtrl->update();

    return ViewState::KEEP_CURRENT;
}

void EnvironmentView::cleanup()
{
    logMessage(LogSeverity::DEBUG, "EnvironmentView cleaned up");

    cleanupHook();

    // entity
    if (environment != nullptr)
    {
        engine.destroyEntity(environment);

        environment = nullptr;
        graphics = nullptr;
        text = nullptr;
        textSub = nullptr;
        textSubAlt = nullptr;
        textSubOptions = nullptr;
        musicCmpt = nullptr;
    }

    // entity
    if (player != nullptr)
    {
        engine.destroyComponent(movement);
        engine.destroyComponent(dialogue);

        movement = nullptr;
        dialogue = nullptr;
    }

    dialogueScreen = nullptr;
    menuHUDScreen = nullptr;
    pauseMenuScreen = nullptr;
    battleMenuCmpt = nullptr;
    pauseMenuCmpt = nullptr;

    dbEntry = nullptr;

    dialogueFirstLine = nullptr;

    animationCtrl->unloadTextures();
    animationCtrl->stop();

    env.cleanup();

    BaseView::cleanup();
}

void EnvironmentView::setupPauseMenu()
{
    pauseMenuCmpt = PauseMenu::getInstance();
    pauseMenuScreen = PauseMenuScreen::getInstance();

    textSubOptions->configureText(TextConfig(textVideoBufferSub, &optionsFontName, optionsFontSize), false);

    pauseMenuScreen->setTextComponent(textSub);
    pauseMenuScreen->setOptionsTextComponent(textSubOptions);
    pauseMenuScreen->setMenu(pauseMenuCmpt);
    pauseMenuCmpt->setVisibleOptions(pauseMenuScreen->getVisibleOptions());
    pauseMenuScreen->setYenText("9,999,999 Yen", TextColor::DARKEST_BLUE);
    pauseMenuScreen->setPersonaText("Ara Mitama", TextColor::DARKEST_BLUE);
    pauseMenuScreen->setArcanaText("Chariot", TextColor::DARKEST_BLUE);
    pauseMenuScreen->setLevelText("Level 99", TextColor::DARKEST_BLUE);
    pauseMenuScreen->setDescriptionText("View Social Link details", TextColor::WHITE);
}

void EnvironmentView::setupMenuHUD(const std::string& location)
{
    menuHUDScreen = MenuHUDScreen::getInstance();

    menuHUDScreen->setTextComponent(textSub);
    menuHUDScreen->setTextContent(location, TextColor::WHITE);
}
