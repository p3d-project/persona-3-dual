#include "EnvironmentView.hpp"
#include "core/globals.hpp"
#include "core/logger.hpp"
#include "modelMeta_generated.h"
#include "systems/BattleSystem.hpp"
#include "utils/FlatBufferLoader.hpp"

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
    const std::string basePath = fatBasePath + "models/makoto/";

    std::vector<std::uint8_t> metaBuffer;
    const auto* meta = aegis::io::loadFlatBuffer<Types::ModelMeta>(
        basePath + "makoto.meta.bin", Types::VerifyModelMetaBuffer, metaBuffer);
    if (!meta || !meta->textures())
    {
        logMessage(LogSeverity::ERROR, "Failed to load model metadata: " + basePath + "makoto.meta.bin");
        return;
    }

    const std::size_t texCount = meta->textures()->size();
    std::vector<GraphicAsset> modelTextures(texCount);
    std::vector<const unsigned int*> bitmaps(texCount, nullptr);

    for (std::size_t i = 0; i < texCount; ++i)
    {
        const auto* slot = meta->textures()->Get(static_cast<flatbuffers::uoffset_t>(i));
        if (slot && slot->name())
        {
            bitmaps[i] = loadBitmap(basePath + slot->name()->str(), modelTextures[i]);
        }
    }

    animationCtrl->loadTexturesFromMeta(meta, bitmaps.data());

    for (std::size_t i = 0; i < texCount; ++i)
    {
        graphics->unloadGraphic(modelTextures[i]);
    }

    if (movement)
    {
        const int walkIdx = AnimationController::getClipIndex(meta, "PLAYER_ROOT_MODEL_MOTION_0002");
        const int idleIdx = AnimationController::getClipIndex(meta, "PLAYER_ROOT_MODEL_MOTION");
        movement->setAnimationIndices(walkIdx >= 0 ? walkIdx : 3, idleIdx >= 0 ? idleIdx : 0);
    }
}

// -------------------------------------------------
// Environment

void EnvironmentView::setupEnvironment()
{
    GraphicAsset envTextures[MAX_ENVIRONMENT_TEXTURES] = {};
    std::array<const unsigned int*, MAX_ENVIRONMENT_TEXTURES> bitmapsEnv = {nullptr};

    const std::string envName = (envConfig && envConfig->name()) ? envConfig->name()->str() : "";
    const std::string basePath = fatBasePath + "environments/" + envName + "/";
    const int textureCount = (envConfig && envConfig->textures()) ? static_cast<int>(envConfig->textures()->size()) : 0;

    for (int i = 0; i < textureCount && i < MAX_ENVIRONMENT_TEXTURES; ++i)
    {
        const auto* tex = envConfig->textures()->Get(static_cast<flatbuffers::uoffset_t>(i));
        if (tex && tex->name())
        {
            bitmapsEnv[i] = loadBitmap(basePath + gritBaseName(tex->name()->c_str()), envTextures[i]);
        }
    }

    if (!env.load(envConfig, bitmapsEnv))
    {
        logMessage(LogSeverity::ERROR, "Failed to load environment " + envName);
        textSub->drawText("EnvironmentView: failed to load environment " + envName, 0, 0, TextColor::Red);
    }

    for (int i = 0; i < textureCount && i < MAX_ENVIRONMENT_TEXTURES; ++i)
    {
        graphics->unloadGraphic(envTextures[i]);
    }
}

// -------------------------------------------------
// Lifecycle

void EnvironmentView::init()
{
    // clearing so nothing from the previous enviorment shows during load
    aegis::render::cleanup3DView();

    if (environment == entt::null)
    {
        environment = registry.create();
        textSubEntity = registry.create();
        textSubAltEntity = registry.create();
        textSubOptionsEntity = registry.create();

        graphics = &registry.emplace_or_replace<GraphicsComponent>(environment);
        musicCmpt = &registry.emplace_or_replace<MusicComponent>(environment);
        sfxCmpt = &registry.emplace_or_replace<SFXComponent>(environment);

        registry.emplace_or_replace<TextComponent>(environment);
        registry.emplace_or_replace<TextComponent>(textSubEntity);
        registry.emplace_or_replace<TextComponent>(textSubAltEntity);
        registry.emplace_or_replace<TextComponent>(textSubOptionsEntity);

        text = &registry.get<TextComponent>(environment);
        textSub = &registry.get<TextComponent>(textSubEntity);
        textSubAlt = &registry.get<TextComponent>(textSubAltEntity);
        textSubOptions = &registry.get<TextComponent>(textSubOptionsEntity);

        graphics->init();
        text->init();
        textSub->init();
        textSubAlt->init();
        textSubOptions->init();
        musicCmpt->init();
        sfxCmpt->init();

        getUISystem().setSFXComponent(sfxCmpt);
    }

    if (player != entt::null)
    {
        movement = &registry.emplace_or_replace<MovementComponent>(player);
        movement->init();
        dialogue = &registry.emplace_or_replace<DialogueComponent>(player);
        dialogue->init();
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
    aegis::render::initialize3DView(default3DConfig);

    // Fog - storing these for now
    // glFogColor(22, 25, 28, 31); // daytime blue
    // glFogColor(30, 25, 16, 31);  // evening orange
    // glFogColor(16, 17, 19, 31);  // rainy gray

    envConfig = getEnvironmentConfig();
    if (!envConfig)
    {
        logMessage(LogSeverity::ERROR, "No EnvironmentConfig for this room");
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
    getCameraSystem().configure(camConfig);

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

    // setup music (room-specific path/loop points)
    setupMusic();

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

    logMessage(LogSeverity::DEBUG,
               "EnvironmentView initialized for: " +
                   ((envConfig && envConfig->name()) ? envConfig->name()->str() : ""));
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

            getUISystem().on_receive(Event::HideAllScreens{});
            getUISystem().on_receive(Event::ShowMenu{battleMenuCmpt});

            movement->stop();
            getCameraSystem().stop();

            startBattle();
        }

        if (!getBattleSystem().isActive() && prevBattleState)
        {
            prevBattleState = false;

            getUISystem().on_receive(Event::HideAllMenus{});
            getUISystem().on_receive(Event::ShowScreen{menuHUDScreen});

            prevEnvironmentState = true;

            movement->start();
            getCameraSystem().start();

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
            getCameraSystem().stop();

            prevPauseState = true;

            // ShowMenu clears textSub, so show the screen after it to keep the text displayed
            getUISystem().on_receive(Event::ShowMenu{pauseMenuCmpt});
            getUISystem().on_receive(Event::ShowScreen{pauseMenuScreen});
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

            getUISystem().on_receive(Event::HideAllMenus{});

            prevEnvironmentState = false;

            movement->start();
            getCameraSystem().start();

            phase = ViewPhase::ENVIRONMENT;
        }

        break;
    }

    case ViewPhase::DIALOGUE:
    {
        bool isActive = dialogue->isActive();

        if (!isActive && !prevDialogueState)
        {
            getUISystem().on_receive(Event::ShowScreen{dialogueScreen});

            movement->stop();
            getCameraSystem().stop();

            if (dialogueFirstLine != nullptr)
            {
                dialogue->start(dialogueFirstLine);
            }

            prevDialogueState = true;
        }
        else if (!isActive && prevDialogueState)
        {
            getUISystem().on_receive(Event::HideAllScreens{});

            prevDialogueState = false;
            prevEnvironmentState = false;

            movement->start();
            getCameraSystem().start();

            phase = ViewPhase::ENVIRONMENT;
        }

        break;
    }

    case ViewPhase::ENVIRONMENT:
    {
        if (!prevEnvironmentState)
        {
            getUISystem().on_receive(Event::ShowScreen{menuHUDScreen});
            prevEnvironmentState = true;
        }

        CharacterPosition charPos = movement->isCharacterAt();
        camPos = getCameraSystem().getCameraPosition();

        if (systemKeysDown & KEY_X)
        {
            textSub->clearScreen();
            prevEnvironmentState = false;

            movement->stop();
            getCameraSystem().stop();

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
                getCameraSystem().stop();

                phase = ViewPhase::PAUSE;
                break;
            }
        }

        ViewState tileResult = onTileCheck(movement->isTileAt(), systemKeysDown);

        if (tileResult != ViewState::KEEP_CURRENT)
        {
            movement->stop();
            getCameraSystem().stop();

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
        glRotateYi(aegis::math::degreesToCyclicAngle(charPos.facingAngle));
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
                             (int)(aegis::math::div(
                                 charPos.x + ae::q20_12_t::from_raw_value(envConfig->world_offset_x()), tileSize)),
                             (int)(aegis::math::div(
                                 charPos.z + ae::q20_12_t::from_raw_value(envConfig->world_offset_z()), tileSize)));
                debugText += buf;
                std::sprintf(buf, "translate(x,z): %d, %d\n", (int)(charPos.x * 100), (int)(charPos.z * 100));
                debugText += buf;
                std::sprintf(buf,
                             "angle(w,c): %d, %d\n",
                             (int)(getCameraSystem().getAngle() * 100),
                             (int)(charPos.facingAngle * 100));
                debugText += buf;

                // screen height - 5 lines * (size of text in each line + spacing between each line)
                textSub->drawText(debugText, 1, 192 - 5 * (fontSize + lineSpacing), TextColor::Red);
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
    if (environment != entt::null)
    {
        if (graphics != nullptr)
        {
            graphics->destroy();
        }
        if (text != nullptr)
        {
            text->destroy();
        }
        if (textSub != nullptr)
        {
            textSub->destroy();
        }
        if (textSubAlt != nullptr)
        {
            textSubAlt->destroy();
        }
        if (textSubOptions != nullptr)
        {
            textSubOptions->destroy();
        }
        if (musicCmpt != nullptr)
        {
            musicCmpt->destroy(registry);
        }
        if (sfxCmpt != nullptr)
        {
            sfxCmpt->destroy();
        }

        registry.destroy(environment);
        if (textSubEntity != entt::null)
        {
            registry.destroy(textSubEntity);
        }
        if (textSubAltEntity != entt::null)
        {
            registry.destroy(textSubAltEntity);
        }
        if (textSubOptionsEntity != entt::null)
        {
            registry.destroy(textSubOptionsEntity);
        }

        environment = entt::null;
        textSubEntity = entt::null;
        textSubAltEntity = entt::null;
        textSubOptionsEntity = entt::null;
        graphics = nullptr;
        text = nullptr;
        textSub = nullptr;
        textSubAlt = nullptr;
        textSubOptions = nullptr;
        musicCmpt = nullptr;
        sfxCmpt = nullptr;
    }

    // entity
    if (player != entt::null)
    {
        if (auto* m = registry.try_get<MovementComponent>(player))
        {
            m->destroy();
            registry.remove<MovementComponent>(player);
        }
        if (auto* d = registry.try_get<DialogueComponent>(player))
        {
            d->destroy();
            registry.remove<DialogueComponent>(player);
        }

        movement = nullptr;
        dialogue = nullptr;
    }

    dialogueScreen = nullptr;
    menuHUDScreen = nullptr;
    pauseMenuScreen = nullptr;
    battleMenuCmpt = nullptr;
    pauseMenuCmpt = nullptr;

    envConfig = nullptr;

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
    pauseMenuScreen->setYenText("9,999,999 Yen", TextColor::DarkestBlue);
    pauseMenuScreen->setPersonaText("Ara Mitama", TextColor::DarkestBlue);
    pauseMenuScreen->setArcanaText("Chariot", TextColor::DarkestBlue);
    pauseMenuScreen->setLevelText("Level 99", TextColor::DarkestBlue);
    pauseMenuScreen->setDescriptionText("View Social Link details", TextColor::White);
}

void EnvironmentView::setupMenuHUD(const std::string& location)
{
    menuHUDScreen = MenuHUDScreen::getInstance();

    menuHUDScreen->setTextComponent(textSub);
    menuHUDScreen->setTextContent(location, TextColor::White);
}
