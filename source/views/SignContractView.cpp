#include "SignContractView.hpp"

#include "core/globals.hpp"
#include "core/logger.hpp"
#include "data/audioDb.hpp"
#include "systems/UISystem.hpp"

#include <cstring>
#include <nds.h>
#include <stdio.h>

void SignContractView::cancelSFX()
{
    sfxCmpt->stopSFX();
}

void SignContractView::init()
{
    if (signContract == entt::null)
    {
        signContract = registry.create();
        graphics = &registry.emplace_or_replace<GraphicsComponent>(signContract);
        musicCmpt = &registry.emplace_or_replace<MusicComponent>(signContract);
        sfxCmpt = &registry.emplace_or_replace<SFXComponent>(signContract);

        graphics->init();
        musicCmpt->init();
        sfxCmpt->init();
    }

    // set both screens to black
    setBrightness(3, -16);

    // setup music
    sfxCmpt->registerSFX(static_cast<SFXId>(SFX::SFX_1));
    sfxCmpt->registerSFX(static_cast<SFXId>(SFX::SFX_2));
    sfxCmpt->registerSFX(static_cast<SFXId>(SFX::SFX_0));
    musicCmpt->registerMusic(registry,
                             getAudioFilepath(AudioType::MENU, static_cast<int>(MenuAudio::MISTIC)),
                             getLoopStart(AudioType::MENU, static_cast<int>(MenuAudio::MISTIC)),
                             getLoopEnd(AudioType::MENU, static_cast<int>(MenuAudio::MISTIC)));

    videoSetMode(MODE_5_2D);
    videoSetModeSub(MODE_3_2D | DISPLAY_BG3_ACTIVE);

    // map vram banks to main engine background
    vramSetBankA(VRAM_A_MAIN_BG_0x06000000);
    vramSetBankD(VRAM_D_MAIN_BG_0x06020000);
    // map vram to sub screen
    vramSetBankC(VRAM_C_SUB_BG);

    // initialize backgrounds
    bg = bgInit(0, BgType_Text8bpp, BgSize_T_256x256, 9, 2);
    bgSetPriority(bg, 0);
    int bgSubId = bgInitSub(0, BgType_Text8bpp, BgSize_T_256x256, 8, 0);

    // load contract background from runtime assets
    GraphicAsset contractBg = graphics->loadGraphic("graphics/SignContractView/backgrounds/contract/contract");

    dmaFillHalfWords(0, bgGetMapPtr(bg), 8192);
    dmaCopy(contractBg.tiles, bgGetGfxPtr(bg), contractBg.tilesLen);
    dmaCopy(contractBg.map, bgGetMapPtr(bg), contractBg.mapLen);

    dmaCopy(contractBg.pal, BG_PALETTE, contractBg.palLen);

    graphics->unloadGraphic(contractBg);

    signContractScreen = SignContractScreen::getInstance();
    bgSub[0] = bgSubId;
    getUISystem().on_receive(Event::ConfigureUIScreen{bgSub, bgMain, &oamSub, &oamMain, {signContractScreen}});
    getUISystem().on_receive(Event::ShowScreen{signContractScreen});

    fadeTimer.start(ae::q20_12_t{0.8});
    transitionPhase = TransitionPhase::FADING_IN;

    logMessage(LogSeverity::DEBUG, "SignContractView initialized");
}

ViewState SignContractView::update()
{
    switch (transitionPhase)
    {
    case TransitionPhase::FADING_IN:
    {
        if (fadeTimer.isFinished())
        {
            setBrightness(3, 0);
            transitionPhase = TransitionPhase::IDLE;
        }
        else
        {
            int brightness = -16 + (fadeTimer.getProgress().raw_value() >> 8);
            setBrightness(3, brightness);
        }
        break;
    }

    case TransitionPhase::IDLE:
    {
        if (signContractScreen->update() == 1)
        {
            cancelSFX();
            musicCmpt->pauseMusic();
            fadeTimer.start(ae::q20_12_t{0.85});
            transitionPhase = TransitionPhase::FADING_OUT;
        }

        if (systemKeysDown & KEY_TOUCH)
        {
            touchRead(&touch);

            if (signContractScreen->onTouch(&touch) == 1)
            {
                cancelSFX();
                musicCmpt->pauseMusic();
                fadeTimer.start(ae::q20_12_t{0.85});
                transitionPhase = TransitionPhase::FADING_OUT;
            }
            else
            {
                cancelSFX();
                sfxCmpt->playSFX(static_cast<SFXId>(SFX::SFX_1), 255, 128);
            }
        }
        break;
    }

    case TransitionPhase::FADING_OUT:
    {
        if (fadeTimer.isFinished())
        {
            setBrightness(3, -16);
            return ViewState::CUTSCENE_2;
        }
        else
        {
            int fadeVal = fadeTimer.getProgress().raw_value() >> 8;
            setBrightness(3, -fadeVal);
        }
        break;
    }
    }

    return ViewState::KEEP_CURRENT;
}

void SignContractView::cleanup()
{
    if (signContract != entt::null)
    {
        if (graphics != nullptr)
        {
            graphics->destroy();
        }
        if (musicCmpt != nullptr)
        {
            musicCmpt->destroy(registry);
        }
        if (sfxCmpt != nullptr)
        {
            sfxCmpt->destroy();
        }
        registry.destroy(signContract);

        signContract = entt::null;
        graphics = nullptr;
        signContractScreen = nullptr;
        musicCmpt = nullptr;
        sfxCmpt = nullptr;
    }

    BaseView::cleanup();
}
