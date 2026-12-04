#include "systems/SceneSystem.hpp"
#include "core/globals.hpp"
#include "core/logger.hpp"
#include "data/AssetDb.hpp"
#include "data/audioDb.hpp"
#include "modelMeta_generated.h"
#include "systems/AudioSystem.hpp"
#include "systems/BattleSystem.hpp"
#include "systems/CameraSystem.hpp"
#include "systems/DialogueSystem.hpp"
#include "systems/PauseMenuSystem.hpp"
#include "ui/ui.hpp"
#include "utils/FlatBufferLoader.hpp"
#include "utils/MathUtils.hpp"
#include "utils/RenderUtils.hpp"
#include "utils/TextUtils.hpp"

#include <cstdio>
#include <nds.h>

namespace p3d
{
namespace
{
std::string gritBaseName(const char* compiledFileName)
{
    std::string name(compiledFileName ? compiledFileName : "");
    static const std::string suffix = ".img.bin";
    if (name.size() > suffix.size() && name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0)
    {
        name.erase(name.size() - suffix.size());
    }
    return name;
}

std::string screenNameFromPath(const std::string& relPath)
{
    std::size_t slash = relPath.find_last_of('/');
    std::string base = (slash != std::string::npos) ? relPath.substr(slash + 1) : relPath;
    std::size_t dot = base.find_last_of('.');
    return (dot != std::string::npos) ? base.substr(0, dot) : base;
}

void playSceneBgm(entt::registry& registry, uint16_t bgmType, uint16_t bgmId)
{
    const auto type = static_cast<AudioType>(bgmType);
    if (type == AudioType::NONE)
    {
        return;
    }
    const std::string relPath = getAudioFilepath(type, static_cast<int>(bgmId));
    if (relPath.empty())
    {
        return;
    }
    const std::string fullPath = aegis::io::getBasePath() + "music/" + relPath + ".qoa";
    aegis::audio::stopAudio(registry);
    aegis::audio::registerAudio(registry, fullPath, getLoopStart(type, bgmId), getLoopEnd(type, bgmId));
    aegis::audio::playAudio();
}

void cleanupHardware(SceneContext& ctx)
{
    setBrightness(3, -16);

    // global components
    Globals::enableBillboards = true;
    Globals::enableCharacterAnim = true;
    Globals::enableDebugPrint = false;
    Globals::isPauseMenuActive = false;

    // disable blending globally to prevent ghosting across scenes
    REG_BLDCNT = 0;
    REG_BLDCNT_SUB = 0;
    REG_BLDALPHA = 0;
    REG_BLDALPHA_SUB = 0;

    bgExtPaletteDisable();
    bgExtPaletteDisableSub();

    // set bg color to black
    setBackdropColor(RGB15(0, 0, 0));
    setBackdropColorSub(RGB15(0, 0, 0));

    // free any allocated intro logo sprite VRAM before clearing OAM
    for (int i = 0; i < 2; ++i)
    {
        if (ctx.intro.logoSprite[i].gfx != nullptr)
        {
            oamFreeGfx(&oamMain, ctx.intro.logoSprite[i].gfx);
            ctx.intro.logoSprite[i].gfx = nullptr;
        }
    }

    // reset sprites
    oamClear(&oamMain, 0, 0);
    oamClear(&oamSub, 0, 0);

    // reset VRAM banks cleanly (matches original BaseView::cleanup)
    vramSetPrimaryBanks(VRAM_A_LCD, VRAM_B_LCD, VRAM_C_LCD, VRAM_D_LCD);
    vramSetBanks_EFG(VRAM_E_LCD, VRAM_F_LCD, VRAM_G_LCD);
    vramSetBankH(VRAM_H_LCD);
    vramSetBankI(VRAM_I_LCD);

    dmaFillHalfWords(0, VRAM_A, 0x20000); // 128 KB
    dmaFillHalfWords(0, VRAM_B, 0x20000); // 128 KB
    dmaFillHalfWords(0, VRAM_C, 0x20000); // 128 KB
    dmaFillHalfWords(0, VRAM_D, 0x20000); // 128 KB
    dmaFillHalfWords(0, VRAM_E, 0x10000); // 64 KB
    dmaFillHalfWords(0, VRAM_H, 0x08000); // 32 KB
    dmaFillHalfWords(0, VRAM_I, 0x04000); // 16 KB
}

void bindSubTextAndUI(entt::registry& registry,
                      SceneContext& ctx,
                      int bgSub0,
                      int bgSub1,
                      int bgSubText,
                      int primaryFontSize,
                      bool initAltFont)
{
    ctx.textVideoBufferSub = bgGetGfxPtr(bgSubText);
    dmaFillHalfWords(0, ctx.textVideoBufferSub, 256 * 192);

    ctx.textSubEntity = registry.create();
    auto& textSub = registry.emplace<TextComponent>(ctx.textSubEntity);
    textSub.init();
    textSub.configureText(TextConfig(ctx.textVideoBufferSub, &ctx.fontName, primaryFontSize));

    TextComponent* textSubAltPtr = nullptr;
    if (initAltFont)
    {
        ctx.textSubAltEntity = registry.create();
        auto& textSubAlt = registry.emplace<TextComponent>(ctx.textSubAltEntity);
        textSubAlt.init();
        textSubAlt.configureText(TextConfig(ctx.textVideoBufferSub, &ctx.fontNameAlt, 16));
        textSubAltPtr = &textSubAlt;
    }

    auto& uiCtx = getOrCreateUIContext(registry);
    uiCtx.bgSub = {bgSub0, bgSub1, bgSubText};
    uiCtx.oamMainPtr = &oamMain;
    uiCtx.oamSubPtr = &oamSub;
    uiCtx.graphics = registry.try_get<GraphicsComponent>(ctx.sceneEntity);
    uiCtx.textSub = &textSub;
    uiCtx.textSubAlt = textSubAltPtr;
}

void loadInitialUIScreens(entt::registry& registry, const P3D::Scene::P3DSceneDef* scene)
{
    if (!scene || !scene->initial_ui_screens())
    {
        return;
    }
    for (flatbuffers::uoffset_t i = 0; i < scene->initial_ui_screens()->size(); ++i)
    {
        const auto* path = scene->initial_ui_screens()->Get(i);
        if (!path)
        {
            continue;
        }
        const std::string rel = path->str();
        loadUIScreen(registry, screenNameFromPath(rel), fatBasePath + rel);
    }
}

void setMainMenuListItems(entt::registry& registry, int depth)
{
    auto* listW = findUIWidget(registry, "main_menu", "main_menu_list");
    if (!listW)
    {
        return;
    }
    auto* list = etl::get_if<UIList>(&listW->data());
    if (!list)
    {
        return;
    }

    list->items.clear();
    if (depth == 0)
    {
        list->items.push_back("Load Game");
        list->items.push_back("Settings");
        list->items.push_back("Return to Title");
    }
    else
    {
        list->items.push_back("Start Game");
        list->items.push_back("Iwatodai Dorm");
        list->items.push_back("Iwatodai Streets");
        list->items.push_back("Station");
        list->items.push_back("Paulownia Mall");
        list->items.push_back("Sign Contract");
    }
    list->selectedIndex = 0;
    list->scrollOffset = 0;
    list->dirty = true;
}

// ===========================================================================
// Scene Setup Helpers (preserving original human-written NDS hardware setup)
// ===========================================================================

void setupSplash(SceneContext& ctx, GraphicsComponent& graphics)
{
    videoSetMode(MODE_3_2D);
    videoSetModeSub(MODE_0_2D);

    vramSetBankA(VRAM_A_MAIN_BG_0x06000000);
    vramSetBankD(VRAM_D_MAIN_BG_0x06020000);
    vramSetBankC(VRAM_C_SUB_BG);

    bgExtPaletteEnable();
    bgExtPaletteEnableSub();

    setBrightness(3, -16);

    int bgMain = bgInit(2, BgType_Text8bpp, BgSize_T_256x256, 10, 3);
    int bgSub = bgInitSub(1, BgType_Text8bpp, BgSize_T_256x256, 1, 2);
    bgSetPriority(bgMain, 0);
    bgSetPriority(bgSub, 0);

    dmaFillHalfWords(0, bgGetMapPtr(bgMain), 2048);
    dmaFillHalfWords(0, bgGetMapPtr(bgSub), 2048);

    if (const auto* sp = ctx.activeScene->splash())
    {
        if (sp->main_bg())
        {
            GraphicAsset g = graphics.loadGraphic(sp->main_bg()->str());
            if (g.tiles && g.tilesLen > 0)
            {
                dmaCopy(g.tiles, bgGetGfxPtr(bgMain), g.tilesLen);
                if (g.map && g.mapLen > 0)
                {
                    dmaCopy(g.map, bgGetMapPtr(bgMain), g.mapLen);
                }
                vramSetBankE(VRAM_E_LCD);
                if (g.pal && g.palLen > 0)
                {
                    dmaCopy(g.pal, &VRAM_E_EXT_PALETTE[2][0], g.palLen);
                }
                vramSetBankE(VRAM_E_BG_EXT_PALETTE);
            }
            graphics.unloadGraphic(g);
        }
        if (sp->sub_bg())
        {
            GraphicAsset g = graphics.loadGraphic(sp->sub_bg()->str());
            if (g.tiles && g.tilesLen > 0)
            {
                dmaCopy(g.tiles, bgGetGfxPtr(bgSub), g.tilesLen);
                if (g.map && g.mapLen > 0)
                {
                    dmaCopy(g.map, bgGetMapPtr(bgSub), g.mapLen);
                }
                vramSetBankH(VRAM_H_LCD);
                if (g.pal && g.palLen > 0)
                {
                    dmaCopy(g.pal, &VRAM_H_EXT_PALETTE[1][0], g.palLen);
                }
                vramSetBankH(VRAM_H_SUB_BG_EXT_PALETTE);
            }
            graphics.unloadGraphic(g);
        }
    }

    bgUpdate();
    ctx.fadeTimer.start(ae::q20_12_t{2.0});
    ctx.transitionPhase = SceneTransitionPhase::FADING_IN;
}

void setupIntro(entt::registry& registry, SceneContext& ctx, GraphicsComponent& graphics)
{
    ctx.intro = IntroChoreographyState{};
    auto& st = ctx.intro;

    // set video mode for 3 text layers and 1 extended rotation layer
    videoSetMode(MODE_3_2D);
    videoSetModeSub(MODE_3_2D);

    // map vram banks
    vramSetBankA(VRAM_A_MAIN_BG_0x06000000);
    vramSetBankD(VRAM_D_MAIN_BG_0x06020000);
    vramSetBankC(VRAM_C_SUB_BG);
    vramSetBankB(VRAM_B_MAIN_SPRITE);

    // enable extended palettes
    bgExtPaletteEnable();
    bgExtPaletteEnableSub();

    // start completely dark
    setBrightness(3, -16);

    // initialize backgrounds (matches original IntroView.cpp)
    st.bg[0] = bgInit(0, BgType_Text8bpp, BgSize_T_512x512, 11, 2);       // silhouette
    st.bg[1] = bgInit(1, BgType_Text8bpp, BgSize_T_256x256, 9, 0);        // room
    st.bg[2] = bgInit(2, BgType_Text8bpp, BgSize_T_256x256, 10, 3);       // sky
    st.bg[3] = bgInit(3, BgType_ExRotation, BgSize_ER_512x512, 19, 8);    // overlay
    st.bgSubLogo = bgInitSub(0, BgType_Text8bpp, BgSize_T_256x256, 0, 1); // attribution
    st.bgSubSky = bgInitSub(1, BgType_Text8bpp, BgSize_T_256x256, 1, 2);  // sky (sub screen)
    st.bgSubText = bgInitSub(3, BgType_Bmp8, BgSize_B8_256x256, 5, 0);    // text (sub screen)

    bgSetPriority(st.bg[0], 1); // silhouette
    bgSetPriority(st.bg[1], 1); // room
    bgSetPriority(st.bg[2], 3); // sky
    bgSetPriority(st.bg[3], 2); // overlay
    bgSetPriority(st.bgSubLogo, 1);
    bgSetPriority(st.bgSubSky, 2);
    bgSetPriority(st.bgSubText, 0);

    dmaFillHalfWords(0, bgGetMapPtr(st.bg[0]), 8192);
    dmaFillHalfWords(0, bgGetMapPtr(st.bg[3]), 8192);
    dmaFillHalfWords(0, bgGetMapPtr(st.bg[1]), 2048);
    dmaFillHalfWords(0, bgGetMapPtr(st.bg[2]), 2048);
    dmaFillHalfWords(0, bgGetMapPtr(st.bgSubLogo), 2048);
    dmaFillHalfWords(0, bgGetMapPtr(st.bgSubSky), 2048);

    const std::string bgPath = "graphics/IntroView/backgrounds/";
    const std::string spritePath = "graphics/IntroView/sprites/";

    GraphicAsset silhouette = graphics.loadGraphic(bgPath + "silhouetteBackground/silhouetteBackground");
    GraphicAsset room = graphics.loadGraphic(bgPath + "roomBackground/roomBackground");
    GraphicAsset sky = graphics.loadGraphic(bgPath + "skyBackground/skyBackground");
    GraphicAsset overlay = graphics.loadGraphic(bgPath + "overlayBackground/overlayBackground");
    GraphicAsset skySub = graphics.loadGraphic(bgPath + "skyBackgroundSub/skyBackgroundSub");
    GraphicAsset attribution = graphics.loadGraphic(bgPath + "attributionBackground/attributionBackground");
    GraphicAsset logoLeft = graphics.loadGraphic(spritePath + "logoSpriteLeft/logoSpriteLeft");
    GraphicAsset logoRight = graphics.loadGraphic(spritePath + "logoSpriteRight/logoSpriteRight");

    if (silhouette.tiles)
    {
        dmaCopy(silhouette.tiles, bgGetGfxPtr(st.bg[0]), silhouette.tilesLen);
        dmaCopy(silhouette.map, bgGetMapPtr(st.bg[0]), silhouette.mapLen);
    }
    if (room.tiles)
    {
        dmaCopy(room.tiles, bgGetGfxPtr(st.bg[1]), room.tilesLen);
        dmaCopy(room.map, bgGetMapPtr(st.bg[1]), room.mapLen);
    }
    if (sky.tiles)
    {
        dmaCopy(sky.tiles, bgGetGfxPtr(st.bg[2]), sky.tilesLen);
        dmaCopy(sky.map, bgGetMapPtr(st.bg[2]), sky.mapLen);
    }
    if (overlay.tiles)
    {
        dmaCopy(overlay.tiles, bgGetGfxPtr(st.bg[3]), overlay.tilesLen);
        dmaCopy(overlay.map, bgGetMapPtr(st.bg[3]), overlay.mapLen);
    }
    if (attribution.tiles)
    {
        dmaCopy(attribution.tiles, bgGetGfxPtr(st.bgSubLogo), attribution.tilesLen);
        dmaCopy(attribution.map, bgGetMapPtr(st.bgSubLogo), attribution.mapLen);
    }
    if (skySub.tiles)
    {
        dmaCopy(skySub.tiles, bgGetGfxPtr(st.bgSubSky), skySub.tilesLen);
        dmaCopy(skySub.map, bgGetMapPtr(st.bgSubSky), skySub.mapLen);
    }

    // copy extended palettes in LCD mode
    vramSetBankE(VRAM_E_LCD);
    vramSetBankH(VRAM_H_LCD);
    if (silhouette.pal)
    {
        dmaCopy(silhouette.pal, &VRAM_E_EXT_PALETTE[0][0], silhouette.palLen);
    }
    if (room.pal)
    {
        dmaCopy(room.pal, &VRAM_E_EXT_PALETTE[1][0], room.palLen);
    }
    if (sky.pal)
    {
        dmaCopy(sky.pal, &VRAM_E_EXT_PALETTE[2][0], sky.palLen);
    }
    if (overlay.pal)
    {
        dmaCopy(overlay.pal, &VRAM_E_EXT_PALETTE[3][0], overlay.palLen);
    }
    if (attribution.pal)
    {
        dmaCopy(attribution.pal, &VRAM_H_EXT_PALETTE[0][0], attribution.palLen);
    }
    if (skySub.pal)
    {
        dmaCopy(skySub.pal, &VRAM_H_EXT_PALETTE[1][0], skySub.palLen);
    }

    // configure sub screen text (cosmetica 24pt)
    bindSubTextAndUI(registry, ctx, st.bgSubLogo, st.bgSubSky, st.bgSubText, 24, false);

    // map extended palette banks back
    vramSetBankE(VRAM_E_BG_EXT_PALETTE);
    vramSetBankH(VRAM_H_SUB_BG_EXT_PALETTE);

    aegis::render::hideBg(st.bg[3]); // hide overlay until choreography reveals it
    bgSetCenter(st.bg[3], 128, 96);
    bgSetScroll(st.bg[3], 256, 256);

    // logo sprites (2x 64x64 256-color)
    st.logoSprite[0] = {SpriteSize_64x64, SpriteColorFormat_256Color, 15, nullptr};
    st.logoSprite[1] = {SpriteSize_64x64, SpriteColorFormat_256Color, 15, nullptr};

    oamInit(&oamMain, SpriteMapping_1D_128, false);
    st.logoSprite[0].gfx = oamAllocateGfx(&oamMain, SpriteSize_64x64, SpriteColorFormat_256Color);
    st.logoSprite[1].gfx = oamAllocateGfx(&oamMain, SpriteSize_64x64, SpriteColorFormat_256Color);

    if (logoLeft.tiles && st.logoSprite[0].gfx)
    {
        dmaCopy(logoLeft.tiles, st.logoSprite[0].gfx, logoLeft.tilesLen);
    }
    if (logoRight.tiles && st.logoSprite[1].gfx)
    {
        dmaCopy(logoRight.tiles, st.logoSprite[1].gfx, logoRight.tilesLen);
    }
    if (logoRight.pal)
    {
        dmaCopy(logoRight.pal, SPRITE_PALETTE, logoRight.palLen);
    }

    bgSetScroll(st.bg[0], -st.silhouetteX, -st.silhouetteY);
    bgUpdate();

    graphics.unloadGraphic(silhouette);
    graphics.unloadGraphic(room);
    graphics.unloadGraphic(sky);
    graphics.unloadGraphic(overlay);
    graphics.unloadGraphic(attribution);
    graphics.unloadGraphic(skySub);
    graphics.unloadGraphic(logoLeft);
    graphics.unloadGraphic(logoRight);

    // register SFX & play scene BGM from FlatBuffers scene config
    aegis::audio::registerSFX(static_cast<SFXId>(SFX::SFX_0));
    aegis::audio::registerSFX(static_cast<SFXId>(SFX::SFX_2));
    if (const auto* intro = ctx.activeScene->intro())
    {
        playSceneBgm(registry, intro->bgm_type(), intro->bgm_id());
    }

    // hide sub screen text and attribution layer initially
    REG_BLDCNT_SUB = BLEND_ALPHA | BLEND_SRC_BG3 | BLEND_SRC_BG0 | BLEND_DST_BG0 | BLEND_DST_BG1 | BLEND_DST_BACKDROP;
    REG_BLDALPHA_SUB = 0 | (16 << 8);

    // hide main skyBackground initially
    REG_BLDCNT = BLEND_ALPHA | BLEND_SRC_BG2 | BLEND_DST_BACKDROP;
    REG_BLDALPHA = 0 | (16 << 8);

    setBrightness(1, -16);
    setBrightness(2, -16);
    ctx.transitionPhase = SceneTransitionPhase::FADING_IN;
    ctx.fadeTimer.start(ae::q20_12_t{1.1});
}

void setupMainMenu(entt::registry& registry, SceneContext& ctx, GraphicsComponent& graphics)
{
    ctx.mainMenu = MainMenuChoreographyState{};
    auto& st = ctx.mainMenu;

    videoSetMode(MODE_5_2D);
    videoSetModeSub(MODE_3_2D | DISPLAY_BG3_ACTIVE);

    vramSetBankA(VRAM_A_MAIN_BG_0x06000000);
    vramSetBankD(VRAM_D_MAIN_BG_0x06020000);
    vramSetBankB(VRAM_B_MAIN_SPRITE);
    vramSetBankC(VRAM_C_SUB_BG);

    bgExtPaletteEnable();

    int bgTextSub = bgInitSub(3, BgType_Bmp8, BgSize_B8_256x256, 4, 0);
    bgSetPriority(bgTextSub, 0);
    bindSubTextAndUI(registry, ctx, -1, -1, bgTextSub, 12, false);

    // draw version label on sub screen
    char versionLabel[16];
    std::snprintf(versionLabel,
                  sizeof(versionLabel),
                  "v%u.%u.%u",
                  static_cast<unsigned>(gameVersion.majorVersion),
                  static_cast<unsigned>(gameVersion.minorVersion),
                  static_cast<unsigned>(gameVersion.patchVersion));
    if (auto* textSub = registry.try_get<TextComponent>(ctx.textSubEntity))
    {
        textSub->drawText(versionLabel, 204, 174, TextColor::Gray);
    }

    loadInitialUIScreens(registry, ctx.activeScene);
    setMainMenuListItems(registry, 0);
    showUIScreen(registry, "main_menu");

    // initialize main backgrounds (matches original MainMenuView.cpp)
    st.bg[0] = bgInit(0, BgType_Text8bpp, BgSize_T_512x512, 4, 0);    // silhouette
    st.bg[1] = bgInit(1, BgType_Text8bpp, BgSize_T_256x256, 9, 2);    // door
    st.bg[2] = bgInit(2, BgType_ExRotation, BgSize_ER_256x256, 8, 5); // fog

    bgSetPriority(st.bg[0], 0); // silhouette
    bgSetPriority(st.bg[2], 1); // fog
    bgSetPriority(st.bg[1], 2); // door

    dmaFillHalfWords(0, bgGetMapPtr(st.bg[0]), 8192);
    dmaFillHalfWords(0, bgGetMapPtr(st.bg[1]), 2048);
    dmaFillHalfWords(0, bgGetMapPtr(st.bg[2]), 2048);

    const std::string bgPath = "graphics/MainMenuView/backgrounds/";
    GraphicAsset silhouetteBg = graphics.loadGraphic(bgPath + "menuSilhouetteBackground/menuSilhouetteBackground");
    GraphicAsset doorBg = graphics.loadGraphic(bgPath + "doorBackground/doorBackground");
    GraphicAsset fogBg = graphics.loadGraphic(bgPath + "fogBackground/fogBackground");

    if (silhouetteBg.tiles)
    {
        dmaCopy(silhouetteBg.tiles, bgGetGfxPtr(st.bg[0]), silhouetteBg.tilesLen);
        dmaCopy(silhouetteBg.map, bgGetMapPtr(st.bg[0]), silhouetteBg.mapLen);
    }
    if (doorBg.tiles)
    {
        dmaCopy(doorBg.tiles, bgGetGfxPtr(st.bg[1]), doorBg.tilesLen);
        dmaCopy(doorBg.map, bgGetMapPtr(st.bg[1]), doorBg.mapLen);
    }
    if (fogBg.tiles)
    {
        dmaCopy(fogBg.tiles, bgGetGfxPtr(st.bg[2]), fogBg.tilesLen);
        dmaCopy(fogBg.map, bgGetMapPtr(st.bg[2]), fogBg.mapLen);
    }

    vramSetBankE(VRAM_E_LCD);
    if (silhouetteBg.pal)
    {
        dmaCopy(silhouetteBg.pal, &VRAM_E_EXT_PALETTE[0][0], silhouetteBg.palLen);
    }
    if (doorBg.pal)
    {
        dmaCopy(doorBg.pal, &VRAM_E_EXT_PALETTE[1][0], doorBg.palLen);
    }
    if (fogBg.pal)
    {
        dmaCopy(fogBg.pal, &VRAM_E_EXT_PALETTE[2][0], fogBg.palLen);
    }
    vramSetBankE(VRAM_E_BG_EXT_PALETTE);

    graphics.unloadGraphic(silhouetteBg);
    graphics.unloadGraphic(doorBg);
    graphics.unloadGraphic(fogBg);

    aegis::render::hideBg(st.bg[2]);
    bgSetCenter(st.bg[2], 128, 96);
    bgSetScroll(st.bg[2], 128, 96);
    bgSetScroll(st.bg[0], -st.silhouetteX, -st.silhouetteY);
    bgUpdate();

    setBrightness(3, -16);

    REG_BLDCNT = BLEND_ALPHA | BLEND_SRC_BG1 | BLEND_DST_BACKDROP;
    REG_BLDALPHA = 0 | (16 << 8);

    aegis::audio::registerSFX(static_cast<SFXId>(SFX::SFX_0));
    aegis::audio::registerSFX(static_cast<SFXId>(SFX::SFX_1));
    aegis::audio::registerSFX(static_cast<SFXId>(SFX::SFX_2));
    if (const auto* mm = ctx.activeScene->main_menu())
    {
        playSceneBgm(registry, mm->bgm_type(), mm->bgm_id());
    }

    ctx.fadeTimer.start(ae::q20_12_t{0.8});
    ctx.transitionPhase = SceneTransitionPhase::FADING_IN;
}

void setupSignContract(entt::registry& registry, SceneContext& ctx, GraphicsComponent& graphics)
{
    setBrightness(3, -16);

    videoSetMode(MODE_5_2D);
    videoSetModeSub(MODE_3_2D | DISPLAY_BG3_ACTIVE);

    vramSetBankA(VRAM_A_MAIN_BG_0x06000000);
    vramSetBankD(VRAM_D_MAIN_BG_0x06020000);
    vramSetBankC(VRAM_C_SUB_BG);

    int bgMain = bgInit(0, BgType_Text8bpp, BgSize_T_256x256, 9, 2);
    bgSetPriority(bgMain, 0);
    int bgSub0 = bgInitSub(0, BgType_Text8bpp, BgSize_T_256x256, 8, 0);
    int bgSubText = bgInitSub(3, BgType_Bmp8, BgSize_B8_256x256, 4, 0);
    bgSetPriority(bgSubText, 0);
    bgSetPriority(bgSub0, 1);

    GraphicAsset contractBg = graphics.loadGraphic("graphics/SignContractView/backgrounds/contract/contract");
    if (contractBg.tiles)
    {
        dmaFillHalfWords(0, bgGetMapPtr(bgMain), 2048);
        dmaCopy(contractBg.tiles, bgGetGfxPtr(bgMain), contractBg.tilesLen);
        if (contractBg.map)
        {
            dmaCopy(contractBg.map, bgGetMapPtr(bgMain), contractBg.mapLen);
        }
        if (contractBg.pal)
        {
            dmaCopy(contractBg.pal, BG_PALETTE, contractBg.palLen);
        }
    }
    graphics.unloadGraphic(contractBg);

    bindSubTextAndUI(registry, ctx, bgSub0, -1, bgSubText, 12, false);
    loadInitialUIScreens(registry, ctx.activeScene);
    showUIScreen(registry, "sign_contract");

    aegis::audio::registerSFX(static_cast<SFXId>(SFX::SFX_0));
    aegis::audio::registerSFX(static_cast<SFXId>(SFX::SFX_1));
    aegis::audio::registerSFX(static_cast<SFXId>(SFX::SFX_2));
    if (const auto* sc = ctx.activeScene->sign_contract())
    {
        ctx.signContractNextScene = sc->next_scene() ? sc->next_scene()->str() : "";
        playSceneBgm(registry, sc->bgm_type(), sc->bgm_id());
    }

    bgUpdate();
    ctx.fadeTimer.start(ae::q20_12_t{0.8});
    ctx.transitionPhase = SceneTransitionPhase::FADING_IN;
}

void setupOverworld(entt::registry& registry, SceneContext& ctx, const P3D::Scene::OverworldSceneConfig* cfg)
{
    if (!cfg)
    {
        return;
    }

    ctx.is3DSceneActive = true;

    // set 3D main + 2D sub video modes & VRAM banks (matches original EnvironmentView.cpp)
    videoSetMode(MODE_5_3D | DISPLAY_BG3_ACTIVE);
    videoSetModeSub(MODE_3_2D | DISPLAY_BG3_ACTIVE | DISPLAY_SPR_ACTIVE);

    vramSetBankA(VRAM_A_TEXTURE_SLOT0);
    vramSetBankB(VRAM_B_TEXTURE_SLOT1);
    vramSetBankC(VRAM_C_SUB_BG);
    vramSetBankD(VRAM_D_SUB_SPRITE);
    vramSetBankE(VRAM_E_MAIN_BG);
    vramSetBankH(VRAM_H_SUB_BG_EXT_PALETTE);
    vramSetBankI(VRAM_I_SUB_SPRITE_EXT_PALETTE);
    bgExtPaletteEnableSub();

    View3DConfig default3DConfig{
        .settings = GL_ANTIALIAS | GL_TEXTURE_2D | GL_FOG | GL_OUTLINE,
        .polyParams = POLY_ALPHA(31) | POLY_CULL_BACK | POLY_FOG,
        .outlineColor = RGB15(0, 0, 0),
        .fogColor = RGBA(22, 25, 28, 31),
    };
    aegis::render::initialize3DView(default3DConfig);

    int bgSub0 = bgInitSub(0, BgType_Text4bpp, BgSize_T_256x256, 0, 1);
    int bgSub1 = bgInitSub(1, BgType_Text4bpp, BgSize_T_256x256, 4, 3);
    int bgSubText = bgInitSub(3, BgType_Bmp8, BgSize_B8_256x256, 4, 0);
    dmaFillHalfWords(0, bgGetMapPtr(bgSub0), 2048);
    dmaFillHalfWords(0, bgGetMapPtr(bgSub1), 2048);
    bgSetPriority(bgSubText, 0);
    bgSetPriority(bgSub0, 1);
    bgSetPriority(bgSub1, 3);
    bgSetPriority(0, 2); // 3D view behind text layer on main screen

    oamInit(&oamSub, SpriteMapping_1D_128, true);
    bindSubTextAndUI(registry, ctx, bgSub0, bgSub1, bgSubText, 12, true);

    auto* graphics = registry.try_get<GraphicsComponent>(ctx.sceneEntity);

    // 1. Environment from assets_db.bin
    const std::string envName = cfg->environment_name() ? cfg->environment_name()->str() : "";
    ctx.envConfig = p3d::db::getEnvironmentConfig(registry, envName.c_str());
    if (ctx.envConfig && graphics)
    {
        GraphicAsset envTextures[MAX_ENVIRONMENT_TEXTURES] = {};
        std::array<const unsigned int*, MAX_ENVIRONMENT_TEXTURES> bitmapsEnv = {nullptr};
        const std::string basePath = fatBasePath + "environments/" + envName + "/";
        const int texCount = ctx.envConfig->textures() ? static_cast<int>(ctx.envConfig->textures()->size()) : 0;
        for (int i = 0; i < texCount && i < MAX_ENVIRONMENT_TEXTURES; ++i)
        {
            const auto* tex = ctx.envConfig->textures()->Get(static_cast<flatbuffers::uoffset_t>(i));
            if (tex && tex->name())
            {
                envTextures[i] = graphics->loadGraphic(basePath + gritBaseName(tex->name()->c_str()));
                bitmapsEnv[i] = reinterpret_cast<const unsigned int*>(envTextures[i].tiles);
            }
        }
        ctx.env.load(ctx.envConfig, bitmapsEnv);
        for (int i = 0; i < texCount && i < MAX_ENVIRONMENT_TEXTURES; ++i)
        {
            graphics->unloadGraphic(envTextures[i]);
        }
    }

    // 2. MovementComponent on player entity (collision map loaded zero-copy from fat:/data/maps/<map_id>.bin)
    auto& movement = registry.emplace_or_replace<MovementComponent>(player);
    movement.init();
    const std::string mapId = cfg->map_id() ? cfg->map_id()->str() : "";
    ctx.collisionMap = aegis::io::loadFlatBuffer<Types::CollisionMap>(
        fatBasePath + "maps/" + mapId + ".bin", Types::VerifyCollisionMapBuffer, ctx.mapBuffer);
    const int mapW = ctx.collisionMap ? static_cast<int>(ctx.collisionMap->width()) : 0;
    const int mapH = ctx.collisionMap ? static_cast<int>(ctx.collisionMap->height()) : 0;
    const uint16_t* mapTiles =
        (ctx.collisionMap && ctx.collisionMap->tiles()) ? ctx.collisionMap->tiles()->data() : nullptr;

    const ae::q20_12_t tileSize{0.062500};
    const ae::q20_12_t worldOffX =
        ctx.envConfig ? ae::q20_12_t::from_raw_value(ctx.envConfig->world_offset_x()) : ae::q20_12_t{0};
    const ae::q20_12_t worldOffZ =
        ctx.envConfig ? ae::q20_12_t::from_raw_value(ctx.envConfig->world_offset_z()) : ae::q20_12_t{0};

    MovementConfig mcfg(mapW,
                        mapH,
                        mapTiles,
                        tileSize,
                        worldOffX,
                        worldOffZ,
                        Point2D<ae::q20_12_t>{ae::q20_12_t{0.1}, ae::q20_12_t{0.1}},
                        ae::q20_12_t::from_raw_value(cfg->speed_raw()),
                        ae::q20_12_t::from_raw_value(cfg->spawn_y_raw()),
                        Point2D<ae::q20_12_t>{ae::q20_12_t::from_raw_value(cfg->spawn_x_raw()),
                                              ae::q20_12_t::from_raw_value(cfg->spawn_z_raw())},
                        ae::q20_12_t::from_raw_value(cfg->facing_angle_raw()));

    ctx.stairsStorage.clear();
    if (const auto* stairs = cfg->stairs())
    {
        for (flatbuffers::uoffset_t i = 0; i < stairs->size(); ++i)
        {
            const auto* s = stairs->Get(i);
            ctx.stairsStorage.push_back(StairSegment{ae::q20_12_t::from_raw_value(s->x0_raw()),
                                                     ae::q20_12_t::from_raw_value(s->z0_raw()),
                                                     ae::q20_12_t::from_raw_value(s->x1_raw()),
                                                     ae::q20_12_t::from_raw_value(s->z1_raw()),
                                                     ae::q20_12_t::from_raw_value(s->half_width_raw()),
                                                     ae::q20_12_t::from_raw_value(s->y0_raw()),
                                                     ae::q20_12_t::from_raw_value(s->y1_raw())});
        }
        mcfg.stairs = ctx.stairsStorage.data();
        mcfg.stairCount = static_cast<int>(ctx.stairsStorage.size());
    }

    ctx.landingsStorage.clear();
    if (const auto* landings = cfg->landings())
    {
        for (flatbuffers::uoffset_t i = 0; i < landings->size(); ++i)
        {
            const auto* l = landings->Get(i);
            ctx.landingsStorage.push_back(HeightRegion{ae::q20_12_t::from_raw_value(l->min_x_raw()),
                                                       ae::q20_12_t::from_raw_value(l->max_x_raw()),
                                                       ae::q20_12_t::from_raw_value(l->min_z_raw()),
                                                       ae::q20_12_t::from_raw_value(l->max_z_raw()),
                                                       ae::q20_12_t::from_raw_value(l->height_raw())});
        }
        mcfg.landings = ctx.landingsStorage.data();
        mcfg.landingCount = static_cast<int>(ctx.landingsStorage.size());
    }

    movement.configureMovement(mcfg);
    movement.start();

    // 3. Camera
    if (const auto* cam = cfg->camera())
    {
        CameraConfig camCfg{};
        camCfg.mode = CameraMode::Follow;
        camCfg.initialAngle = ae::q20_12_t::from_raw_value(cam->initial_angle_raw());
        camCfg.distance = ae::q20_12_t::from_raw_value(cam->distance_raw());
        camCfg.height =
            ae::q20_12_t::from_raw_value(cfg->spawn_y_raw()) + ae::q20_12_t::from_raw_value(cam->height_offset_raw());
        camCfg.lookAhead = ae::q20_12_t::from_raw_value(cam->look_ahead_raw());
        camCfg.angleIncrement = ae::q20_12_t::from_raw_value(cam->angle_increment_raw());
        camCfg.isRotationLocked = cam->rotation_locked();
        getCameraSystem().configure(camCfg);
    }

    // 4. Player model via ModelMeta FlatBuffer
    const std::string modelName = cfg->model_name() ? cfg->model_name()->str() : "makoto";
    const std::string modelDir = fatBasePath + "models/" + modelName + "/";
    auto* animCtrl = AnimationController::getInstance();
    animCtrl->loadModel((modelDir + modelName + ".bin").c_str());

    std::vector<std::uint8_t> metaBuf;
    const auto* meta = aegis::io::loadFlatBuffer<Types::ModelMeta>(
        modelDir + modelName + ".meta.bin", Types::VerifyModelMetaBuffer, metaBuf);
    if (meta && meta->textures() && graphics)
    {
        const std::size_t count = meta->textures()->size();
        std::vector<GraphicAsset> assets(count);
        std::vector<const unsigned int*> bitmaps(count, nullptr);
        for (std::size_t i = 0; i < count; ++i)
        {
            const auto* slot = meta->textures()->Get(static_cast<flatbuffers::uoffset_t>(i));
            if (slot && slot->name())
            {
                assets[i] = graphics->loadGraphic(modelDir + slot->name()->str());
                bitmaps[i] = reinterpret_cast<const unsigned int*>(assets[i].tiles);
            }
        }
        animCtrl->loadTexturesFromMeta(meta, bitmaps.data());
        for (std::size_t i = 0; i < count; ++i)
        {
            graphics->unloadGraphic(assets[i]);
        }
        const int walkIdx = AnimationController::getClipIndex(meta, "PLAYER_ROOT_MODEL_MOTION_0002");
        const int idleIdx = AnimationController::getClipIndex(meta, "PLAYER_ROOT_MODEL_MOTION");
        movement.setAnimationIndices(walkIdx >= 0 ? walkIdx : 3, idleIdx >= 0 ? idleIdx : 0);
    }

    // 5. UI Screens + HUD label + BGM
    loadInitialUIScreens(registry, ctx.activeScene);
    ctx.hudTitle = cfg->hud_title() ? cfg->hud_title()->str() : "";
    if (auto* locW = findUIWidget(registry, "menu_hud", "hud_location"))
    {
        if (auto* lbl = etl::get_if<UILabel>(&locW->data()))
        {
            lbl->text = etl::string_view(ctx.hudTitle.data(), ctx.hudTitle.size());
            lbl->dirty = true;
        }
    }
    showUIScreen(registry, "menu_hud");
    playSceneBgm(registry, cfg->bgm_type(), cfg->bgm_id());

    ctx.fadeTimer.start(ae::q20_12_t{0.5});
    ctx.transitionPhase = SceneTransitionPhase::FADING_IN;
}

// ===========================================================================
// Per-frame Scene Update Helpers
// ===========================================================================

void updateSplash(entt::registry& registry, SceneContext& ctx)
{
    const auto* sp = ctx.activeScene->splash();
    if (!sp)
    {
        return;
    }

    switch (ctx.transitionPhase)
    {
    case SceneTransitionPhase::FADING_IN:
    {
        if (ctx.fadeTimer.isFinished())
        {
            setBrightness(3, 0);
            ctx.transitionPhase = SceneTransitionPhase::IDLE;
            ctx.fadeTimer.start(ae::q20_12_t{1.5});
        }
        else
        {
            int brightness = -16 + (ctx.fadeTimer.getProgress().raw_value() >> 8);
            setBrightness(3, brightness);
        }
        break;
    }
    case SceneTransitionPhase::IDLE:
    {
        if (ctx.fadeTimer.isFinished() || (systemKeysDown & (KEY_A | KEY_START)) != 0)
        {
            ctx.transitionPhase = SceneTransitionPhase::FADING_OUT;
            ctx.fadeTimer.start(ae::q20_12_t{2.0});
        }
        break;
    }
    case SceneTransitionPhase::FADING_OUT:
    {
        if (ctx.fadeTimer.isFinished())
        {
            setBrightness(3, -16);
            if (sp->next_scene())
            {
                requestSceneTransition(registry, sp->next_scene()->str());
            }
        }
        else
        {
            int fadeVal = ctx.fadeTimer.getProgress().raw_value() >> 8;
            setBrightness(3, -fadeVal);
        }
        break;
    }
    }
}

void updateVideo(entt::registry& registry, SceneContext& ctx)
{
    const auto* vid = ctx.activeScene->video();
    if (!vid)
    {
        return;
    }

    auto* ctrl = VideoController::getInstance();

    switch (ctx.transitionPhase)
    {
    case SceneTransitionPhase::FADING_IN:
        ctx.transitionPhase = SceneTransitionPhase::IDLE;
        break;

    case SceneTransitionPhase::IDLE:
    {
        if (vid->skippable() && (systemKeysDown & (KEY_A | KEY_START | KEY_TOUCH)) != 0)
        {
            ctrl->stopInternalAudio();
            ctx.fadeTimer.start(ae::q20_12_t{0.3});
            ctx.transitionPhase = SceneTransitionPhase::FADING_OUT;
            break;
        }

        if (ctrl->update() == VideoPlaybackState::Finished)
        {
            ctrl->stopInternalAudio();
            if (vid->next_scene())
            {
                requestSceneTransition(registry, vid->next_scene()->str());
            }
        }
        break;
    }

    case SceneTransitionPhase::FADING_OUT:
    {
        if (ctx.fadeTimer.isFinished())
        {
            setBrightness(3, -16);
            if (vid->next_scene())
            {
                requestSceneTransition(registry, vid->next_scene()->str());
            }
        }
        else
        {
            int fadeVal = ctx.fadeTimer.getProgress().raw_value() >> 8;
            setBrightness(3, -fadeVal);
        }
        break;
    }
    }
}

void updateIntro(entt::registry& registry, SceneContext& ctx)
{
    auto& st = ctx.intro;

    switch (ctx.transitionPhase)
    {
    case SceneTransitionPhase::FADING_IN:
    {
        if (!st.skyFadeIn)
        {
            if (ctx.fadeTimer.isFinished())
            {
                setBrightness(1, 0);
                st.skyFadeIn = true;
                ctx.fadeTimer.start(ae::q20_12_t{2});
            }
            else
            {
                int brightness = -16 + (ctx.fadeTimer.getProgress().raw_value() >> 8);
                setBrightness(1, brightness);
            }
        }
        else
        {
            if (ctx.fadeTimer.isFinished())
            {
                ctx.transitionPhase = SceneTransitionPhase::IDLE;
                REG_BLDALPHA = 16 | (0 << 8);
                setBrightness(2, 0);
            }
            else
            {
                int fadeVal = ctx.fadeTimer.getProgress().raw_value() >> 8;
                REG_BLDALPHA = fadeVal | ((16 - fadeVal) << 8);
                setBrightness(2, -16 + fadeVal);
            }
        }
        break;
    }

    case SceneTransitionPhase::IDLE:
    {
        bool transitionTriggered = false;
        const auto* intro = ctx.activeScene->intro();

        if ((systemKeysDown & (KEY_A | KEY_START | KEY_TOUCH)) != 0)
        {
            aegis::audio::playSFX(static_cast<SFXId>(SFX::SFX_2), 255, 128);
            st.pendingNextScene = (intro && intro->next_scene()) ? intro->next_scene()->str() : "scenes/main_menu.bin";
            transitionTriggered = true;
        }
        else if ((systemKeysDown & KEY_B) != 0)
        {
            aegis::audio::playSFX(static_cast<SFXId>(SFX::SFX_0), 255, 128);
            st.pendingNextScene = "scenes/intro_video.bin";
            transitionTriggered = true;
        }

        if (transitionTriggered)
        {
            aegis::audio::pauseAudio();
            ctx.transitionPhase = SceneTransitionPhase::FADING_OUT;
            ctx.fadeTimer.start(ae::q20_12_t{0.85});
            break;
        }

        // scroll silhouette background
        if (st.silhouetteX < 0 && frame % 5 == 0)
        {
            st.silhouetteX += (-st.silhouetteX) / 6 + 1;
            if (st.silhouetteX > 0)
            {
                st.silhouetteX = 0;
            }
        }

        if (st.silhouetteY > 0 && frame % 5 == 0)
        {
            st.silhouetteY -= (st.silhouetteY / 6) + 1;
            if (st.silhouetteY < 0)
            {
                st.silhouetteY = 0;
            }
        }

        bgSetScroll(st.bg[0], -st.silhouetteX, -st.silhouetteY);

        if (st.silhouetteX < 0 || st.silhouetteY > 0)
        {
            return;
        }

        if (st.animateText)
        {
            st.durationCounter++;
            if (st.durationCounter >= st.duration)
            {
                st.durationCounter = 0;
                st.textAlpha += st.textAlphaDirection;

                if (st.textAlpha >= 16)
                {
                    st.textAlpha = 16;
                    st.textAlphaDirection = -1;
                }
                else if (st.textAlpha <= 0)
                {
                    st.textAlpha = 0;
                    st.textAlphaDirection = 1;
                }

                REG_BLDCNT_SUB = BLEND_ALPHA | BLEND_SRC_BG3 | BLEND_DST_BG0 | BLEND_DST_BG1 | BLEND_DST_BACKDROP;
                REG_BLDALPHA_SUB = st.textAlpha | ((16 - st.textAlpha) << 8);
            }
        }

        // setup logoSprite
        if (!st.displayLogo)
        {
            st.displayLogo = true;
            SpriteRenderState srs0 = {st.logoSprite[0], 5, 128};
            SpriteRenderState srs1 = {st.logoSprite[1], 69, 128};
            std::array<SpriteRenderState, 2> states = {srs0, srs1};

            for (int id = 0; id < 2; ++id)
            {
                const auto& srs = states[static_cast<std::size_t>(id)];
                oamSet(&oamMain,
                       id,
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
                oamMain.oamMemory[id].attribute[0] |= ATTR0_TYPE_BLENDED;
            }

            REG_BLDCNT = BLEND_ALPHA | BLEND_SRC_SPRITE | BLEND_DST_BG0 | BLEND_DST_BG1 | BLEND_DST_BG2;
            REG_BLDALPHA = 0 | (16 << 8);

            REG_BLDCNT_SUB = BLEND_ALPHA | BLEND_SRC_BG0 | BLEND_DST_BG1 | BLEND_DST_BACKDROP;
            REG_BLDALPHA_SUB = 0 | (16 << 8);
        }

        // fade in attribution text layer and logoSprite
        if (st.logoOpacity < 16 && frame % 4 == 0)
        {
            st.logoOpacity++;
            REG_BLDALPHA = st.logoOpacity | ((16 - st.logoOpacity) << 8);
            REG_BLDALPHA_SUB = st.logoOpacity | ((16 - st.logoOpacity) << 8);
        }

        if (st.logoOpacity < 16)
        {
            return;
        }

        oamMain.oamMemory[0].attribute[0] &= ~ATTR0_TYPE_BLENDED;
        oamMain.oamMemory[1].attribute[0] &= ~ATTR0_TYPE_BLENDED;

        // setup animated "Press Any Button" text
        if (!st.animateText)
        {
            st.animateText = true;
            REG_BLDCNT_SUB = BLEND_ALPHA | BLEND_SRC_BG3 | BLEND_DST_BG0 | BLEND_DST_BG1 | BLEND_DST_BACKDROP;
            REG_BLDALPHA_SUB = st.textAlpha | ((16 - st.textAlpha) << 8);
            if (auto* textSub = registry.try_get<TextComponent>(ctx.textSubEntity))
            {
                textSub->drawText("\xFF\x02\x01Press Any Button", 35, 82, TextColor::White);
            }
        }

        // setup blending for overlay
        if (!st.displayOverlay)
        {
            st.displayOverlay = true;
            REG_BLDCNT = BLEND_ALPHA | BLEND_SRC_BG3 | BLEND_DST_BG2;
            REG_BLDALPHA = 0 | (16 << 8);
            aegis::render::showBg(st.bg[3]);
        }

        // fade in overlay
        if (st.overlayOpacity < 6 && frame % 4 == 0)
        {
            st.overlayOpacity++;
            REG_BLDALPHA = st.overlayOpacity | ((16 - st.overlayOpacity) << 8);
        }

        // rotate overlay
        if (frame % 4 == 0)
        {
            st.waveAngle += 50;
            int angle = ae::math::sin(static_cast<ae::angle16_t>(st.waveAngle)).raw_value();
            int rotationSpeed = st.baseSpeed + ((angle * st.fluctuation) >> 12);
            st.currentRotation += static_cast<u16>(rotationSpeed);
            bgSetRotateScale(st.bg[3], st.currentRotation, 256, 256);
        }
        break;
    }

    case SceneTransitionPhase::FADING_OUT:
    {
        if (ctx.fadeTimer.isFinished())
        {
            setBrightness(3, -16);
            requestSceneTransition(registry, st.pendingNextScene);
        }
        else
        {
            int fadeVal = ctx.fadeTimer.getProgress().raw_value() >> 8;
            setBrightness(3, -fadeVal);
        }
        break;
    }
    }
}

void updateMainMenu(entt::registry& registry, SceneContext& ctx)
{
    auto& st = ctx.mainMenu;

    switch (ctx.transitionPhase)
    {
    case SceneTransitionPhase::FADING_IN:
    {
        if (!st.doorFadeIn)
        {
            if (ctx.fadeTimer.isFinished())
            {
                setBrightness(1, 0);
                st.doorFadeIn = true;
                ctx.fadeTimer.start(ae::q20_12_t{2.0});
            }
            else
            {
                int brightness = -16 + (ctx.fadeTimer.getProgress().raw_value() >> 8);
                setBrightness(1, brightness);
            }
        }
        else
        {
            if (ctx.fadeTimer.isFinished())
            {
                ctx.transitionPhase = SceneTransitionPhase::IDLE;
                REG_BLDALPHA = 16 | (0 << 8);
            }
            else
            {
                int fadeVal = ctx.fadeTimer.getProgress().raw_value() >> 8;
                REG_BLDALPHA = fadeVal | ((16 - fadeVal) << 8);
            }
        }
        break;
    }

    case SceneTransitionPhase::IDLE:
    {
        if (st.isSilhouetteStillMoving)
        {
            if (systemKeysDown != 0)
            {
                st.silhouetteX = 0;
                st.silhouetteY = 0;
                st.isSilhouetteStillMoving = false;
            }

            if (st.silhouetteX < 0 && frame % 5 == 0)
            {
                st.silhouetteX += (-st.silhouetteX) / 6 + 1;
            }
            if (st.silhouetteY > 0 && frame % 5 == 0)
            {
                st.silhouetteY -= (st.silhouetteY / 6) + 1;
            }

            if (st.silhouetteX >= 0)
            {
                st.silhouetteX = 0;
            }
            if (st.silhouetteY <= 0)
            {
                st.silhouetteY = 0;
            }
            if (st.silhouetteX == 0 && st.silhouetteY == 0)
            {
                st.isSilhouetteStillMoving = false;
                st.brightness = 0;
            }
            bgSetScroll(st.bg[0], -st.silhouetteX, -st.silhouetteY);
            break;
        }

        // fade in bottom screen text
        if (st.brightness < 16 && frame % 4 == 0)
        {
            st.brightness++;
            setBrightness(2, st.brightness - 16);
        }

        // setup blending for fog
        if (!st.displayFog)
        {
            st.displayFog = true;
            REG_BLDCNT = BLEND_ALPHA | BLEND_SRC_BG2 | BLEND_DST_BACKDROP | BLEND_DST_BG1;
            REG_BLDALPHA = 0 | (16 << 8);
            aegis::render::showBg(st.bg[2]);
        }

        if (st.displayFog && st.fogOpacity < 6 && frame % 4 == 0)
        {
            st.fogOpacity++;
            REG_BLDALPHA = st.fogOpacity | ((16 - st.fogOpacity) << 8);
        }

        if (st.displayFog && frame % 4 == 0)
        {
            st.waveAngle += 50;
            int angle = ae::math::sin(static_cast<ae::angle16_t>(st.waveAngle)).raw_value();
            int rotationSpeed = st.baseSpeed + ((angle * st.fluctuation) >> 12);
            st.currentRotation += static_cast<u16>(rotationSpeed);
            bgSetRotateScale(st.bg[2], st.currentRotation, 256, 256);
        }

        // handle menu selection once bottom screen is visible
        if ((systemKeysDown & KEY_B) != 0)
        {
            aegis::audio::playSFX(static_cast<SFXId>(SFX::SFX_0), 255, 128);
            if (st.submenuDepth > 0)
            {
                st.submenuDepth = 0;
                setMainMenuListItems(registry, 0);
            }
            else
            {
                aegis::audio::pauseAudio();
                st.pendingNextScene = "scenes/intro.bin";
                ctx.fadeTimer.start(ae::q20_12_t{0.6});
                ctx.transitionPhase = SceneTransitionPhase::FADING_OUT;
            }
            break;
        }

        if ((systemKeysDown & KEY_A) != 0)
        {
            int sel = 0;
            if (auto* listW = findUIWidget(registry, "main_menu", "main_menu_list"))
            {
                if (auto* list = etl::get_if<UIList>(&listW->data()))
                {
                    sel = list->selectedIndex;
                }
            }

            aegis::audio::playSFX(static_cast<SFXId>(SFX::SFX_2), 255, 128);

            if (st.submenuDepth == 0)
            {
                if (sel == 0) // Load Game -> level select submenu
                {
                    st.submenuDepth = 1;
                    setMainMenuListItems(registry, 1);
                }
                else if (sel == 2) // Return to Title
                {
                    aegis::audio::pauseAudio();
                    st.pendingNextScene = "scenes/intro.bin";
                    ctx.fadeTimer.start(ae::q20_12_t{0.6});
                    ctx.transitionPhase = SceneTransitionPhase::FADING_OUT;
                }
            }
            else
            {
                static constexpr const char* kLevelScenes[] = {
                    "scenes/cutscene_1.bin",
                    "scenes/iwatodai_dorm.bin",
                    "scenes/iwatodai_streets.bin",
                    "scenes/station.bin",
                    "scenes/paulownia_mall.bin",
                    "scenes/sign_contract.bin",
                };
                if (sel >= 0 && sel < 6)
                {
                    aegis::audio::pauseAudio();
                    st.pendingNextScene = kLevelScenes[sel];
                    ctx.fadeTimer.start(ae::q20_12_t{0.6});
                    ctx.transitionPhase = SceneTransitionPhase::FADING_OUT;
                }
            }
        }
        break;
    }

    case SceneTransitionPhase::FADING_OUT:
    {
        if (ctx.fadeTimer.isFinished())
        {
            setBrightness(3, -16);
            requestSceneTransition(registry, st.pendingNextScene);
        }
        else
        {
            int fadeVal = ctx.fadeTimer.getProgress().raw_value() >> 8;
            setBrightness(3, -fadeVal);
        }
        break;
    }
    }
}

void updateSignContract(entt::registry& registry, SceneContext& ctx)
{
    switch (ctx.transitionPhase)
    {
    case SceneTransitionPhase::FADING_IN:
    {
        if (ctx.fadeTimer.isFinished())
        {
            setBrightness(3, 0);
            ctx.transitionPhase = SceneTransitionPhase::IDLE;
        }
        else
        {
            int brightness = -16 + (ctx.fadeTimer.getProgress().raw_value() >> 8);
            setBrightness(3, brightness);
        }
        break;
    }

    case SceneTransitionPhase::IDLE:
    {
        if ((systemKeysDown & (KEY_START | KEY_A)) != 0)
        {
            aegis::audio::stopSFX();
            aegis::audio::pauseAudio();
            ctx.fadeTimer.start(ae::q20_12_t{0.85});
            ctx.transitionPhase = SceneTransitionPhase::FADING_OUT;
        }
        else if ((systemKeysDown & KEY_TOUCH) != 0)
        {
            aegis::audio::stopSFX();
            aegis::audio::playSFX(static_cast<SFXId>(SFX::SFX_1), 255, 128);
        }
        break;
    }

    case SceneTransitionPhase::FADING_OUT:
    {
        if (ctx.fadeTimer.isFinished())
        {
            setBrightness(3, -16);
            if (!ctx.signContractNextScene.empty())
            {
                requestSceneTransition(registry, ctx.signContractNextScene);
            }
        }
        else
        {
            int fadeVal = ctx.fadeTimer.getProgress().raw_value() >> 8;
            setBrightness(3, -fadeVal);
        }
        break;
    }
    }
}

void updateOverworld(entt::registry& registry, SceneContext& ctx, const P3D::Scene::OverworldSceneConfig* cfg)
{
    if (!cfg)
    {
        return;
    }

    if (ctx.transitionPhase == SceneTransitionPhase::FADING_IN)
    {
        if (ctx.fadeTimer.isFinished())
        {
            setBrightness(3, 0);
            ctx.transitionPhase = SceneTransitionPhase::IDLE;
        }
        else
        {
            int brightness = -16 + (ctx.fadeTimer.getProgress().raw_value() >> 8);
            setBrightness(3, brightness);
        }
    }

    const bool modalActive = isDialogueActive(registry) || isBattleActive(registry) || isPauseMenuActive(registry);

    if (!modalActive && (systemKeysDown & KEY_X) != 0)
    {
        openPauseMenu(registry);
        return;
    }

    auto* movement = registry.try_get<MovementComponent>(player);
    if (!modalActive && movement && movement->active)
    {
        const ae::q20_12_t dt = ae::math::div(ae::q20_12_t{1}, ae::q20_12_t{60});
        movement->update(dt, systemKeysHeld, &getCameraSystem(), Globals::enableCharacterAnim);

        // Evaluate data-driven TileTriggerDefs
        const TileType tile = movement->isTileAt();
        bool matchedPrompt = false;
        if (const auto* triggers = cfg->triggers())
        {
            for (flatbuffers::uoffset_t i = 0; i < triggers->size(); ++i)
            {
                const auto* trig = triggers->Get(i);
                if (!trig || static_cast<TileType>(trig->tile_id()) != tile)
                {
                    continue;
                }
                if (trig->prompt() && trig->prompt()->size() > 0)
                {
                    matchedPrompt = true;
                    if (!ctx.promptShown)
                    {
                        ctx.promptText = trig->prompt()->str();
                        if (auto* locW = findUIWidget(registry, "menu_hud", "hud_location"))
                        {
                            if (auto* lbl = etl::get_if<UILabel>(&locW->data()))
                            {
                                lbl->text = etl::string_view(ctx.promptText.data(), ctx.promptText.size());
                                lbl->dirty = true;
                            }
                        }
                        ctx.promptShown = true;
                    }
                }

                if (!trig->require_confirm() || (systemKeysDown & KEY_A) != 0)
                {
                    const std::string target = trig->target() ? trig->target()->str() : "";
                    switch (trig->action())
                    {
                    case P3D::Scene::TriggerAction_Transition:
                        requestSceneTransition(registry, target);
                        return;
                    case P3D::Scene::TriggerAction_Dialogue:
                        startDialogue(registry, fatBasePath + target);
                        return;
                    case P3D::Scene::TriggerAction_Battle:
                        startBattle(registry, "player", {"junpei", "yukari"}, {"cowardly_maya", "merciless_maya"});
                        return;
                    default:
                        break;
                    }
                }
            }
        }

        if (!matchedPrompt && ctx.promptShown)
        {
            if (auto* locW = findUIWidget(registry, "menu_hud", "hud_location"))
            {
                if (auto* lbl = etl::get_if<UILabel>(&locW->data()))
                {
                    lbl->text = etl::string_view(ctx.hudTitle.data(), ctx.hudTitle.size());
                    lbl->dirty = true;
                }
            }
            ctx.promptShown = false;
        }
    }

    // 3D Render pass
    if (movement)
    {
        const CharacterPosition pos = movement->isCharacterAt();
        CharacterPosition camTarget = pos;
        camTarget.y = pos.y + ae::q20_12_t::from_raw_value(cfg->camera_y_offset_raw());
        getCameraSystem().setCharacterPosition(camTarget);
        const CameraPosition camPos = getCameraSystem().getCameraPosition();

        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();
        gluLookAtf32(camPos.eye.x.raw_value(),
                     camPos.eye.y.raw_value(),
                     camPos.eye.z.raw_value(),
                     camPos.target.x.raw_value(),
                     camPos.target.y.raw_value(),
                     camPos.target.z.raw_value(),
                     0,
                     inttof32(1),
                     0);

        ctx.env.draw();
        if (Globals::enableBillboards)
        {
            ctx.env.drawBillboards(true, camPos.eye.x, camPos.eye.y, camPos.eye.z);
        }

        glPushMatrix();
        glTranslatef32(pos.x.raw_value(), pos.y.raw_value(), pos.z.raw_value());
        glRotateYi(degreesToAngle(static_cast<int>(pos.facingAngle)));
        auto* animCtrl = AnimationController::getInstance();
        animCtrl->update();
        animCtrl->render();
        glPopMatrix(1);

        glFlush(0);
    }
}
} // namespace

void requestSceneTransition(entt::registry& registry, const std::string& sceneRelPath)
{
    auto& ctx = registry.ctx().contains<SceneContext>() ? registry.ctx().get<SceneContext>()
                                                        : registry.ctx().emplace<SceneContext>();
    ctx.pendingScenePath = sceneRelPath;
}

void unloadP3DScene(entt::registry& registry)
{
    auto* ctx = registry.ctx().find<SceneContext>();
    if (!ctx)
    {
        return;
    }

    endDialogue(registry);
    endBattle(registry);
    closePauseMenu(registry);
    unloadAllUIScreens(registry);
    aegis::audio::stopAudio(registry);
    aegis::audio::stopSFX();
    VideoController::getInstance()->cleanup();

    if (ctx->is3DSceneActive)
    {
        AnimationController::getInstance()->unloadTextures();
        AnimationController::getInstance()->stop();
        ctx->env.cleanup();
        aegis::render::cleanup3DView();
        ctx->is3DSceneActive = false;
    }

    ctx->envConfig = nullptr;
    ctx->collisionMap = nullptr;
    ctx->mapBuffer.clear();

    if (registry.valid(player) && registry.all_of<MovementComponent>(player))
    {
        registry.remove<MovementComponent>(player);
    }
    if (ctx->textSubEntity != entt::null && registry.valid(ctx->textSubEntity))
    {
        if (auto* tc = registry.try_get<TextComponent>(ctx->textSubEntity))
        {
            tc->destroy();
        }
        registry.destroy(ctx->textSubEntity);
        ctx->textSubEntity = entt::null;
    }
    if (ctx->textSubAltEntity != entt::null && registry.valid(ctx->textSubAltEntity))
    {
        if (auto* tc = registry.try_get<TextComponent>(ctx->textSubAltEntity))
        {
            tc->destroy();
        }
        registry.destroy(ctx->textSubAltEntity);
        ctx->textSubAltEntity = entt::null;
    }
    if (ctx->sceneEntity != entt::null && registry.valid(ctx->sceneEntity))
    {
        if (auto* g = registry.try_get<GraphicsComponent>(ctx->sceneEntity))
        {
            g->destroy();
        }
        registry.destroy(ctx->sceneEntity);
        ctx->sceneEntity = entt::null;
    }

    if (auto* uiCtx = registry.ctx().find<UIContext>())
    {
        uiCtx->graphics = nullptr;
        uiCtx->textSub = nullptr;
        uiCtx->textSubAlt = nullptr;
        uiCtx->textMain = nullptr;
    }

    cleanupHardware(*ctx);

    ctx->activeScene = nullptr;
    ctx->sceneBuffer.clear();
    ctx->promptShown = false;
}

bool loadP3DScene(entt::registry& registry, const std::string& sceneRelPath)
{
    unloadP3DScene(registry);

    auto& ctx = registry.ctx().contains<SceneContext>() ? registry.ctx().get<SceneContext>()
                                                        : registry.ctx().emplace<SceneContext>();

    const std::string fullPath = fatBasePath + sceneRelPath;
    ctx.activeScene = aegis::io::loadFlatBuffer<P3D::Scene::P3DSceneDef>(
        fullPath, P3D::Scene::VerifyP3DSceneDefBuffer, ctx.sceneBuffer);
    if (!ctx.activeScene)
    {
        logMessage(LogSeverity::ERROR, "SceneSystem: failed to load scene " + fullPath);
        return false;
    }

    ctx.sceneEntity = registry.create();
    auto& graphics = registry.emplace<GraphicsComponent>(ctx.sceneEntity);
    graphics.init();

    setBrightness(3, -16);

    switch (ctx.activeScene->kind())
    {
    case P3D::Scene::SceneKind_Splash:
        setupSplash(ctx, graphics);
        break;

    case P3D::Scene::SceneKind_Video:
    {
        if (const auto* vid = ctx.activeScene->video(); vid && vid->filename())
        {
            VideoController::getInstance()->init(
                vid->filename()->str(), ae::q20_12_t::from_raw_value(vid->fps_raw()), &registry);
            setBrightness(1, 0);
            setBrightness(2, -16);
            ctx.transitionPhase = SceneTransitionPhase::IDLE;
        }
        break;
    }

    case P3D::Scene::SceneKind_Intro:
        setupIntro(registry, ctx, graphics);
        break;

    case P3D::Scene::SceneKind_MainMenu:
        setupMainMenu(registry, ctx, graphics);
        break;

    case P3D::Scene::SceneKind_SignContract:
        setupSignContract(registry, ctx, graphics);
        break;

    case P3D::Scene::SceneKind_Overworld:
        setupOverworld(registry, ctx, ctx.activeScene->overworld());
        break;
    }

    logMessage(LogSeverity::DEBUG, "SceneSystem: loaded " + sceneRelPath);
    return true;
}

void sceneSystem(entt::registry& registry)
{
    auto* ctx = registry.ctx().find<SceneContext>();
    if (!ctx)
    {
        return;
    }

    if (!ctx->pendingScenePath.empty())
    {
        const std::string next = std::move(ctx->pendingScenePath);
        ctx->pendingScenePath.clear();
        loadP3DScene(registry, next);
        return;
    }

    if (!ctx->activeScene)
    {
        return;
    }

    switch (ctx->activeScene->kind())
    {
    case P3D::Scene::SceneKind_Splash:
        updateSplash(registry, *ctx);
        break;

    case P3D::Scene::SceneKind_Video:
        updateVideo(registry, *ctx);
        break;

    case P3D::Scene::SceneKind_Intro:
        updateIntro(registry, *ctx);
        break;

    case P3D::Scene::SceneKind_MainMenu:
        updateMainMenu(registry, *ctx);
        break;

    case P3D::Scene::SceneKind_SignContract:
        updateSignContract(registry, *ctx);
        break;

    case P3D::Scene::SceneKind_Overworld:
        updateOverworld(registry, *ctx, ctx->activeScene->overworld());
        break;
    }
}

} // namespace p3d
