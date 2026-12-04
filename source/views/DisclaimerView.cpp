#include "DisclaimerView.hpp"
#include "core/globals.hpp"
#include "core/logger.hpp"
#include <nds.h>

void DisclaimerView::init()
{
    if (disclaimer == entt::null)
    {
        disclaimer = registry.create();
        graphics = &registry.emplace_or_replace<GraphicsComponent>(disclaimer);
        graphics->init();
    }

    // set video mode for 3 text layers and 1 extended rotation layer
    videoSetMode(MODE_3_2D);
    // set sub video mode for 4 text layers
    videoSetModeSub(MODE_0_2D);

    // map vram bank A and D to main engine background (slot 0)
    vramSetBankA(VRAM_A_MAIN_BG_0x06000000);
    vramSetBankD(VRAM_D_MAIN_BG_0x06020000);
    // map vram bank B to sub engine background
    vramSetBankC(VRAM_C_SUB_BG);

    // enable extended palettes
    bgExtPaletteEnable();
    bgExtPaletteEnableSub();

    // set brightness on bottom screen to completely dark (no visible image)
    setBrightness(2, -16);

    // initialize backgrounds
    // check https://mtheall.com/vram.html to ensure bg fit in vram
    bg[0] = bgInit(2, BgType_Text8bpp, BgSize_T_256x256, 10, 3);   // caution (main screen)
    bg[1] = bgInitSub(1, BgType_Text8bpp, BgSize_T_256x256, 1, 2); // caution (sub screen)

    // need to set priority to properly display
    // 0 is highest, 3 is lowest
    bgSetPriority(bg[0], 0);
    bgSetPriority(bg[1], 0);

    // reset background vram
    // 256x256 backgrounds use 2048 bytes of map memory
    dmaFillHalfWords(0, bgGetMapPtr(bg[0]), 2048);
    dmaFillHalfWords(0, bgGetMapPtr(bg[1]), 2048);

    // copy graphics to vram
    std::string bgPath = "graphics/DisclaimerView/backgrounds/";
    GraphicAsset bgCaution = graphics->loadGraphic(bgPath + "cautionBackground/cautionBackground");
    GraphicAsset bgCautionSub = graphics->loadGraphic(bgPath + "cautionBackgroundSub/cautionBackgroundSub");

    if (bgCaution.tiles && bgCaution.tilesLen > 0)
    {
        dmaCopy(bgCaution.tiles, bgGetGfxPtr(bg[0]), bgCaution.tilesLen);
    }
    if (bgCautionSub.tiles && bgCautionSub.tilesLen > 0)
    {
        dmaCopy(bgCautionSub.tiles, bgGetGfxPtr(bg[1]), bgCautionSub.tilesLen);
    }

    // copy maps to vram
    if (bgCaution.map && bgCaution.mapLen > 0)
    {
        dmaCopy(bgCaution.map, bgGetMapPtr(bg[0]), bgCaution.mapLen);
    }
    if (bgCautionSub.map && bgCautionSub.mapLen > 0)
    {
        dmaCopy(bgCautionSub.map, bgGetMapPtr(bg[1]), bgCautionSub.mapLen);
    }

    // can only write to extended palettes in LCD mode
    vramSetBankE(VRAM_E_LCD); // for main engine
    vramSetBankH(VRAM_H_LCD); // for subv engine

    // copy palettes to extended palette area
    if (bgCaution.pal && bgCaution.palLen > 0)
    {
        dmaCopy(bgCaution.pal, &VRAM_E_EXT_PALETTE[2][0], bgCaution.palLen); /// bg 2, slot 0
    }
    if (bgCautionSub.pal && bgCautionSub.palLen > 0)
    {
        dmaCopy(bgCautionSub.pal, &VRAM_H_EXT_PALETTE[1][0], bgCautionSub.palLen);
    }

    // map vram to extended palette
    vramSetBankE(VRAM_E_BG_EXT_PALETTE);
    vramSetBankH(VRAM_H_SUB_BG_EXT_PALETTE);

    bgUpdate();

    graphics->unloadGraphic(bgCaution);
    graphics->unloadGraphic(bgCautionSub);

    fadeTimer.start(ae::q20_12_t{2.0});
    transitionPhase = TransitionPhase::FADING_IN;

    logMessage(LogSeverity::DEBUG, "DisclaimerView initialized");
}

ViewState DisclaimerView::update()
{
    switch (transitionPhase)
    {
    case TransitionPhase::FADING_IN:
    {
        if (fadeTimer.isFinished())
        {
            setBrightness(3, 0);
            transitionPhase = TransitionPhase::IDLE;
            fadeTimer.start(ae::q20_12_t{1.5});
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
        if (fadeTimer.isFinished())
        {
            transitionPhase = TransitionPhase::FADING_OUT;
            fadeTimer.start(ae::q20_12_t{2.0});
        }
        break;
    }

    case TransitionPhase::FADING_OUT:
    {
        if (fadeTimer.isFinished())
        {
            setBrightness(3, -16);
            return ViewState::INTRO_VIDEO;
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

void DisclaimerView::cleanup()
{
    if (disclaimer != entt::null)
    {
        if (graphics != nullptr)
        {
            graphics->destroy();
        }
        registry.destroy(disclaimer);

        disclaimer = entt::null;
        graphics = nullptr;
    }
    BaseView::cleanup();
}
