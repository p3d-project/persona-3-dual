#include "IntroView.hpp"
#include "core/globals.hpp"
#include "core/logger.hpp"
#include "data/audioDb.hpp"
#include "systems/UISystem.hpp"

#include <maxmod9.h>
#include <nds.h>
#include <string>

void IntroView::init()
{
    if (intro == entt::null)
    {
        intro = registry.create();
        graphics = &registry.emplace_or_replace<GraphicsComponent>(intro);
        text = &registry.emplace_or_replace<TextComponent>(intro);
        musicCmpt = &registry.emplace_or_replace<MusicComponent>(intro);
        sfxCmpt = &registry.emplace_or_replace<SFXComponent>(intro);

        graphics->init();
        text->init();
        musicCmpt->init();
        sfxCmpt->init();
    }

    // set video mode for 3 text layers and 1 extended rotation layer
    videoSetMode(MODE_3_2D);
    videoSetModeSub(MODE_3_2D);

    // map vram bank A and D to main engine background (slot 0)
    vramSetBankA(VRAM_A_MAIN_BG_0x06000000);
    vramSetBankD(VRAM_D_MAIN_BG_0x06020000);
    // map vram bank B to sub engine background
    vramSetBankC(VRAM_C_SUB_BG);
    // map vram bank B to main engine sprites (slot 0)
    vramSetBankB(VRAM_B_MAIN_SPRITE);

    // enable extended palettes
    bgExtPaletteEnable();
    bgExtPaletteEnableSub();

    // set brightness on both screen to completely dark (no visible image)
    setBrightness(3, -16);

    // initialize backgrounds
    // check https://mtheall.com/vram.html to ensure bg fit in vram
    bg[0] = bgInit(0, BgType_Text8bpp, BgSize_T_512x512, 11, 2);       // silhouette
    bg[1] = bgInit(1, BgType_Text8bpp, BgSize_T_256x256, 9, 0);        // room
    bg[2] = bgInit(2, BgType_Text8bpp, BgSize_T_256x256, 10, 3);       // sky
    bg[3] = bgInit(3, BgType_ExRotation, BgSize_ER_512x512, 19, 8);    // overlay
    bgSubLogo = bgInitSub(0, BgType_Text8bpp, BgSize_T_256x256, 0, 1); // logo
    bgSubSky = bgInitSub(1, BgType_Text8bpp, BgSize_T_256x256, 1, 2);  // sky (sub screen)
    bgSubText = bgInitSub(3, BgType_Bmp8, BgSize_B8_256x256, 5, 0);    // text (sub screen)
    textVideoBufferSub = (uint16_t*)bgGetGfxPtr(bgSubText);

    // need to set priority to properly display
    // 0 is highest, 3 is lowest
    bgSetPriority(bg[0], 1); // silhouette
    bgSetPriority(bg[1], 1); // room
    bgSetPriority(bg[2], 3); // sky
    bgSetPriority(bg[3], 2); // overlay
    // adjust sub screen image and console to sit correctly on each other
    bgSetPriority(bgSubLogo, 1);
    bgSetPriority(bgSubSky, 2);
    bgSetPriority(bgSubText, 0);

    // reset background vram
    // 512x512 backgrounds use 8192 bytes of map memory
    // calculated using (512 / 8) * (512 / 8) * 2
    // the DS divides pixels into 8x8 tiles (hence we divide by 8) and we use 16-bit colour (which is 2 bytes)
    dmaFillHalfWords(0, bgGetMapPtr(bg[0]), 8192); // silhouette
    dmaFillHalfWords(0, bgGetMapPtr(bg[3]), 8192); // overlay
    // 256x256 backgrounds use 2048 bytes of map memory
    dmaFillHalfWords(0, bgGetMapPtr(bg[1]), 2048); // room
    dmaFillHalfWords(0, bgGetMapPtr(bg[2]), 2048); // sky
    dmaFillHalfWords(0, bgGetMapPtr(bgSubLogo), 2048);
    dmaFillHalfWords(0, bgGetMapPtr(bgSubSky), 2048);

    std::string bgPath = "graphics/IntroView/backgrounds/";
    std::string spritePath = "graphics/IntroView/sprites/";

    GraphicAsset silhouette = graphics->loadGraphic(bgPath + "silhouetteBackground/silhouetteBackground");
    GraphicAsset room = graphics->loadGraphic(bgPath + "roomBackground/roomBackground");
    GraphicAsset sky = graphics->loadGraphic(bgPath + "skyBackground/skyBackground");
    GraphicAsset overlay = graphics->loadGraphic(bgPath + "overlayBackground/overlayBackground");
    GraphicAsset skySub = graphics->loadGraphic(bgPath + "skyBackgroundSub/skyBackgroundSub");

    GraphicAsset attribution = graphics->loadGraphic(bgPath + "attributionBackground/attributionBackground");
    GraphicAsset logoLeft = graphics->loadGraphic(spritePath + "logoSpriteLeft/logoSpriteLeft");
    GraphicAsset logoRight = graphics->loadGraphic(spritePath + "logoSpriteRight/logoSpriteRight");

    // copy graphics to vram
    dmaCopy(silhouette.tiles, bgGetGfxPtr(bg[0]), silhouette.tilesLen);
    dmaCopy(room.tiles, bgGetGfxPtr(bg[1]), room.tilesLen);
    dmaCopy(sky.tiles, bgGetGfxPtr(bg[2]), sky.tilesLen);
    dmaCopy(overlay.tiles, bgGetGfxPtr(bg[3]), overlay.tilesLen);
    dmaCopy(attribution.tiles, bgGetGfxPtr(bgSubLogo), attribution.tilesLen);
    dmaCopy(skySub.tiles, bgGetGfxPtr(bgSubSky), skySub.tilesLen);

    // copy maps to vram
    dmaCopy(silhouette.map, bgGetMapPtr(bg[0]), silhouette.mapLen);
    dmaCopy(room.map, bgGetMapPtr(bg[1]), room.mapLen);
    dmaCopy(sky.map, bgGetMapPtr(bg[2]), sky.mapLen);
    dmaCopy(overlay.map, bgGetMapPtr(bg[3]), overlay.mapLen);
    dmaCopy(attribution.map, bgGetMapPtr(bgSubLogo), attribution.mapLen);
    dmaCopy(skySub.map, bgGetMapPtr(bgSubSky), skySub.mapLen);

    // can only write to extended palettes in LCD mode
    vramSetBankE(VRAM_E_LCD); // for main engine
    vramSetBankH(VRAM_H_LCD); // for subv engine

    // copy palettes to extended palette area
    dmaCopy(silhouette.pal, &VRAM_E_EXT_PALETTE[0][0], silhouette.palLen);
    dmaCopy(room.pal, &VRAM_E_EXT_PALETTE[1][0], room.palLen);
    dmaCopy(sky.pal, &VRAM_E_EXT_PALETTE[2][0], sky.palLen);
    dmaCopy(overlay.pal, &VRAM_E_EXT_PALETTE[3][0], overlay.palLen);
    dmaCopy(attribution.pal, &VRAM_H_EXT_PALETTE[0][0], attribution.palLen);
    dmaCopy(skySub.pal, &VRAM_H_EXT_PALETTE[1][0], skySub.palLen);

    // configure text component
    text->configureText(TextConfig(textVideoBufferSub, &FONT_NAME, FONT_SIZE));

    // map vram to extended palette
    vramSetBankE(VRAM_E_BG_EXT_PALETTE);
    vramSetBankH(VRAM_H_SUB_BG_EXT_PALETTE);

    aegis::render::hideBg(bg[3]); // hide overlay
    bgSetCenter(bg[3], 128, 96);  // pivot point on the screen (at the screen's center)
    bgSetScroll(bg[3], 256, 256); // pivot point on the image (at the image's center)

    // showing logo as sprite
    logoSprite[0] = {SpriteSize_64x64, SpriteColorFormat_256Color, 15};
    logoSprite[1] = {SpriteSize_64x64, SpriteColorFormat_256Color, 15};

    // initialize sub sprite engine with 1D mapping, 128 byte boundry, no external palette support
    oamInit(&oamMain, SpriteMapping_1D_128, false);

    // allocating space for sprite graphics
    logoSprite[0].gfx = oamAllocateGfx(&oamMain, SpriteSize_64x64, SpriteColorFormat_256Color);
    logoSprite[1].gfx = oamAllocateGfx(&oamMain, SpriteSize_64x64, SpriteColorFormat_256Color);

    dmaCopy(logoLeft.tiles, logoSprite[0].gfx, logoLeft.tilesLen);
    dmaCopy(logoRight.tiles, logoSprite[1].gfx, logoRight.tilesLen);

    // NOTE: left and right will use the same palette. Just ensure that the order of colours when indexed
    // is THE SAME for both images!
    dmaCopy(logoRight.pal, SPRITE_PALETTE, logoRight.palLen);

    // for slide in animation
    // move camera to the empty right half of the 512px wide background
    bgSetScroll(bg[0], -silhouetteX, -silhouetteY);
    bgUpdate();

    // unload all graphics now that it's copied to vram
    graphics->unloadGraphic(silhouette);
    graphics->unloadGraphic(room);
    graphics->unloadGraphic(sky);
    graphics->unloadGraphic(overlay);
    graphics->unloadGraphic(attribution);
    graphics->unloadGraphic(skySub);
    graphics->unloadGraphic(logoLeft);
    graphics->unloadGraphic(logoRight);

    // point to music
    sfxCmpt->registerSFX(static_cast<SFXId>(SFX::SFX_0));
    sfxCmpt->registerSFX(static_cast<SFXId>(SFX::SFX_2));
    musicCmpt->registerMusic(registry,
                             getAudioFilepath(AudioType::MENU, static_cast<int>(MenuAudio::TIGHTROPE)),
                             getLoopStart(AudioType::MENU, static_cast<int>(MenuAudio::TIGHTROPE)),
                             getLoopEnd(AudioType::MENU, static_cast<int>(MenuAudio::TIGHTROPE)));

    // hide sub screen text and attribution text layer
    REG_BLDCNT_SUB = BLEND_ALPHA | BLEND_SRC_BG3 | BLEND_SRC_BG0 | BLEND_DST_BG0 | BLEND_DST_BG1 | BLEND_DST_BACKDROP;
    REG_BLDALPHA_SUB = 0 | (16 << 8);

    // hide main skyBackground
    // blend control. takes effect mode / source / destination
    REG_BLDCNT = BLEND_ALPHA | BLEND_SRC_BG2 | BLEND_DST_BACKDROP;

    setBrightness(1, -16);
    transitionPhase = TransitionPhase::FADING_IN;
    fadeTimer.start(ae::q20_12_t{1.1});

    logMessage(LogSeverity::DEBUG, "IntroView initialized");
}

ViewState IntroView::update()
{
    switch (transitionPhase)
    {
    case TransitionPhase::FADING_IN:
    {
        if (!skyFadeIn)
        {
            if (fadeTimer.isFinished())
            {
                setBrightness(1, 0);
                skyFadeIn = true;
                fadeTimer.start(ae::q20_12_t{2});
            }
            else
            {
                int brightness = -16 + (fadeTimer.getProgress().raw_value() >> 8);
                setBrightness(1, brightness);
            }
        }
        else
        {
            if (fadeTimer.isFinished())
            {
                transitionPhase = TransitionPhase::IDLE;
                setBrightness(2, 0);
            }
            else
            {
                int fadeVal = fadeTimer.getProgress().raw_value() >> 8;

                REG_BLDALPHA = fadeVal | ((16 - fadeVal) << 8);
                setBrightness(2, -16 + fadeVal);
            }
        }

        break;
    }

    case TransitionPhase::IDLE:
    {
        bool transitionTriggered = false;

        // transition to menu state on any input
        if ((systemKeysDown & KEY_A) || (systemKeysDown & KEY_START) || (systemKeysDown & KEY_TOUCH))
        {
            sfxCmpt->playSFX(static_cast<SFXId>(SFX::SFX_2), 255, 128);
            nextViewState = ViewState::MAIN_MENU;
            transitionTriggered = true;
        }
        else if (systemKeysDown & KEY_B)
        {
            sfxCmpt->playSFX(static_cast<SFXId>(SFX::SFX_0), 255, 128);
            nextViewState = ViewState::INTRO_VIDEO;
            transitionTriggered = true;
        }

        if (transitionTriggered)
        {
            musicCmpt->pauseMusic();
            transitionPhase = TransitionPhase::FADING_OUT;
            fadeTimer.start(ae::q20_12_t{0.85});
            break;
        }

        // scroll silhouette background
        // animate X (moving right towards 0)
        if (silhouetteX < 0 && frame % 5 == 0)
        {
            silhouetteX += (-silhouetteX) / 6 + 1;
            if (silhouetteX > 0)
            {
                silhouetteX = 0;
            }
        }

        // animate Y (moving up towards 0)
        if (silhouetteY > 0 && frame % 5 == 0)
        {
            silhouetteY += (-silhouetteY) / 6 + 1;
            if (silhouetteY < 0)
            {
                silhouetteY = 0;
            }
        }

        bgSetScroll(bg[0], -silhouetteX, -silhouetteY);

        // perform code after silhouette slide-in
        if (silhouetteX < 0 || silhouetteY < 0)
        {
            return ViewState::KEEP_CURRENT;
        }

        if (animateText)
        {
            durationCounter++;

            if (durationCounter >= duration)
            {
                durationCounter = 0;
                textAlpha += textAlphaDirection;

                if (textAlpha >= 16)
                {
                    textAlpha = 16;
                    textAlphaDirection = -1; // Start fading out
                }
                else if (textAlpha <= 0)
                {
                    textAlpha = 0;
                    textAlphaDirection = 1; // Start fading in
                }

                REG_BLDCNT_SUB = BLEND_ALPHA | BLEND_SRC_BG3 | BLEND_DST_BG0 | BLEND_DST_BG1 | BLEND_DST_BACKDROP;
                REG_BLDALPHA_SUB = textAlpha | ((16 - textAlpha) << 8);
            }
        }

        // setup logoSprite
        if (!displayLogo)
        {
            displayLogo = true;
            int spriteId = 0;
            for (SpriteRenderState& srs : spriteRenderStates)
            {
                oamSet(&oamMain,
                       spriteId++,
                       srs.x,
                       srs.y,
                       srs.priority,
                       srs.sprite.paletteAlpha,
                       srs.sprite.size,
                       srs.sprite.format,
                       srs.sprite.gfx,
                       srs.affineIndex,
                       srs.sizeDouble,
                       srs.hide,
                       srs.hflip,
                       srs.vflip,
                       srs.mosaic);

                oamMain.oamMemory[spriteId].attribute[0] |= ATTR0_TYPE_BLENDED;
            }

            // setup fade for main screen sprites
            REG_BLDCNT = BLEND_ALPHA | BLEND_SRC_SPRITE | BLEND_DST_BG0 | BLEND_DST_BG1 | BLEND_DST_BG2;
            REG_BLDALPHA = 0 | (16 << 8);

            // setup fade for sub screen attribution text layer
            REG_BLDCNT_SUB = BLEND_ALPHA | BLEND_SRC_BG0 | BLEND_DST_BG1 | BLEND_DST_BACKDROP;
            REG_BLDALPHA_SUB = 0 | (16 << 8);
        }

        // fade in attribution text layer and logoSprite
        if (logoOpacity < 16 && frame % 4 == 0)
        {
            logoOpacity++;
            REG_BLDALPHA = logoOpacity | ((16 - logoOpacity) << 8);
            REG_BLDALPHA_SUB = logoOpacity | ((16 - logoOpacity) << 8);
        }

        // code after sprite fade in
        if (logoOpacity < 16)
        {
            oamMain.oamMemory[0].attribute[0] &= ~ATTR0_TYPE_BLENDED; // disable sprite blending
            oamMain.oamMemory[1].attribute[0] &= ~ATTR0_TYPE_BLENDED; // disable sprite blending
            return ViewState::KEEP_CURRENT;
        }

        // setup animated text
        if (logoOpacity >= 16 && !animateText)
        {
            animateText = true;
            REG_BLDCNT_SUB = BLEND_ALPHA | BLEND_SRC_BG3 | BLEND_DST_BG0 | BLEND_DST_BG1 | BLEND_DST_BACKDROP;
            REG_BLDALPHA_SUB = textAlpha | ((16 - textAlpha) << 8);
            text->drawText("\xFF\x02\x01Press Any Button", 35, 82, TextColor::White);
        }

        // setup blending for overlay
        if (!displayOverlay)
        {
            displayOverlay = true;
            REG_BLDCNT = BLEND_ALPHA | BLEND_SRC_BG3 | BLEND_DST_BG2;
            REG_BLDALPHA = 0 | (16 << 8);
            aegis::render::showBg(bg[3]);
        }

        // fade in overlay
        if (overlayOpacity < 6 && frame % 4 == 0)
        {
            overlayOpacity++;
            REG_BLDALPHA = overlayOpacity | ((16 - overlayOpacity) << 8);
        }

        // rotate overlay
        if (frame % 4 == 0)
        {
            waveAngle += 50;
            int angle = aegis::math::sin(static_cast<ae::angle16_t>(waveAngle)).raw_value();
            int rotationSpeed = baseSpeed + ((angle * fluctuation) >> 12);
            currentRotation += rotationSpeed;
            bgSetRotateScale(bg[3], currentRotation, 256, 256);
        }

        // default state
        return ViewState::KEEP_CURRENT;
    }
    case TransitionPhase::FADING_OUT:
    {
        if (fadeTimer.isFinished())
        {
            setBrightness(3, -16);
            return nextViewState;
        }
        else
        {
            ae::q20_12_t progress = fadeTimer.getProgress();
            int fadeVal = progress.raw_value() >> 8; // 0-16
            setBrightness(3, -fadeVal);
        }
        break;
    }
    }

    return ViewState::KEEP_CURRENT;
}

void IntroView::cleanup()
{
    if (intro != entt::null)
    {
        if (graphics != nullptr)
        {
            graphics->destroy();
        }
        if (text != nullptr)
        {
            text->destroy();
        }
        if (musicCmpt != nullptr)
        {
            musicCmpt->destroy(registry);
        }
        if (sfxCmpt != nullptr)
        {
            sfxCmpt->destroy();
        }
        registry.destroy(intro);

        intro = entt::null;
        graphics = nullptr;
        text = nullptr;
        musicCmpt = nullptr;
        sfxCmpt = nullptr;
    }

    // clear all sprites from oam
    oamClear(&oamMain, 0, 0);

    // free allocated sprite vram
    for (int i = 0; i < 2; ++i)
    {
        if (logoSprite[i].gfx != nullptr)
        {
            oamFreeGfx(&oamMain, logoSprite[i].gfx);
            logoSprite[i].gfx = nullptr;
        }
    }

    BaseView::cleanup();
}
