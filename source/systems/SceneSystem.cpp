#include "systems/SceneSystem.hpp"
#include "core/globals.hpp"
#include "core/logger.hpp"
#include "data/AssetDb.hpp"
#include "data/audioDb.hpp"
#include "maps/iwatodai_dorm_floor_1.hpp"
#include "maps/iwatodai_streets.hpp"
#include "maps/paulownia_mall.hpp"
#include "maps/station.hpp"
#include "modelMeta_generated.h"
#include "systems/AudioSystem.hpp"
#include "systems/BattleSystem.hpp"
#include "systems/CameraSystem.hpp"
#include "systems/DialogueSystem.hpp"
#include "systems/PauseMenuSystem.hpp"
#include "ui/ui.hpp"
#include "utils/FlatBufferLoader.hpp"
#include "utils/RenderUtils.hpp"

#include <nds.h>

namespace p3d
{
namespace
{
struct MapBinding
{
    int width = 0;
    int height = 0;
    const uint16_t* tiles = nullptr;
};

MapBinding resolveCollisionMap(const std::string& mapId)
{
    if (mapId == "iwatodai_dorm_floor_1")
    {
        return {IWATODAI_DORM_FLOOR_1_MAP_WIDTH, IWATODAI_DORM_FLOOR_1_MAP_HEIGHT, &iwatodai_dorm_floor_1_map[0][0]};
    }
    if (mapId == "iwatodai_streets")
    {
        return {IWATODAI_STREETS_MAP_WIDTH, IWATODAI_STREETS_MAP_HEIGHT, &iwatodai_streets_map[0][0]};
    }
    if (mapId == "paulownia_mall")
    {
        return {PAULOWNIA_MALL_MAP_WIDTH, PAULOWNIA_MALL_MAP_HEIGHT, &paulownia_mall_map[0][0]};
    }
    if (mapId == "station")
    {
        return {STATION_MAP_WIDTH, STATION_MAP_HEIGHT, &station_map[0][0]};
    }
    return {};
}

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
    const std::string path = getAudioFilepath(type, static_cast<int>(bgmId));
    if (path.empty())
    {
        return;
    }
    aegis::audio::stopAudio(registry);
    aegis::audio::registerAudio(registry, path, getLoopStart(type, bgmId), getLoopEnd(type, bgmId));
    aegis::audio::playAudio();
}

void setupSubTextAndUI(entt::registry& registry, SceneContext& ctx)
{
    videoSetModeSub(MODE_5_2D);
    vramSetBankC(VRAM_C_SUB_BG);
    vramSetBankD(VRAM_D_SUB_SPRITE);

    int bgSubText = bgInitSub(3, BgType_Bmp8, BgSize_B8_256x256, 4, 0);
    int bgSub0 = bgInitSub(0, BgType_Text4bpp, BgSize_T_256x256, 0, 1);
    int bgSub1 = bgInitSub(1, BgType_Text4bpp, BgSize_T_256x256, 2, 2);
    bgSetPriority(bgSubText, 0);
    bgSetPriority(bgSub0, 1);
    bgSetPriority(bgSub1, 2);

    ctx.textVideoBufferSub = bgGetGfxPtr(bgSubText);
    dmaFillHalfWords(0, ctx.textVideoBufferSub, 256 * 192);
    dmaFillHalfWords(0, bgGetMapPtr(bgSub0), 2048);
    dmaFillHalfWords(0, bgGetMapPtr(bgSub1), 2048);

    ctx.textSubEntity = registry.create();
    ctx.textSubAltEntity = registry.create();
    auto& textSub = registry.emplace<TextComponent>(ctx.textSubEntity);
    auto& textSubAlt = registry.emplace<TextComponent>(ctx.textSubAltEntity);
    textSub.init();
    textSubAlt.init();
    textSub.configureText(TextConfig(ctx.textVideoBufferSub, &ctx.fontName, 12));
    textSubAlt.configureText(TextConfig(ctx.textVideoBufferSub, &ctx.fontNameAlt, 16));

    auto& uiCtx = getOrCreateUIContext(registry);
    uiCtx.bgSub = {bgSub0, bgSub1, bgSubText};
    uiCtx.oamMainPtr = &oamMain;
    uiCtx.oamSubPtr = &oamSub;
    uiCtx.graphics = registry.try_get<GraphicsComponent>(ctx.sceneEntity);
    uiCtx.textSub = &textSub;
    uiCtx.textSubAlt = &textSubAlt;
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

void setupOverworld(entt::registry& registry, SceneContext& ctx, const P3D::Scene::OverworldSceneConfig* cfg)
{
    if (!cfg)
    {
        return;
    }

    View3DConfig default3DConfig{
        .fogColor = RGBA(22, 25, 28, 31),
    };
    aegis::render::initialize3DView(default3DConfig);
    setupSubTextAndUI(registry, ctx);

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

    // 2. MovementComponent on player entity
    auto& movement = registry.emplace_or_replace<MovementComponent>(player);
    movement.init();
    const MapBinding map = resolveCollisionMap(cfg->map_id() ? cfg->map_id()->str() : "");
    const ae::q20_12_t tileSize{0.062500};
    const ae::q20_12_t worldOffX =
        ctx.envConfig ? ae::q20_12_t::from_raw_value(ctx.envConfig->world_offset_x()) : ae::q20_12_t{0};
    const ae::q20_12_t worldOffZ =
        ctx.envConfig ? ae::q20_12_t::from_raw_value(ctx.envConfig->world_offset_z()) : ae::q20_12_t{0};

    MovementConfig mcfg(map.width,
                        map.height,
                        const_cast<uint16_t*>(map.tiles),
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
}

void updateOverworld(entt::registry& registry, SceneContext& ctx, const P3D::Scene::OverworldSceneConfig* cfg)
{
    if (!cfg)
    {
        return;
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
    VideoController::getInstance()->cleanup();

    AnimationController::getInstance()->unloadTextures();
    AnimationController::getInstance()->stop();
    ctx->env.cleanup();
    ctx->envConfig = nullptr;

    if (registry.valid(player) && registry.all_of<MovementComponent>(player))
    {
        registry.remove<MovementComponent>(player);
    }
    if (ctx->textSubEntity != entt::null && registry.valid(ctx->textSubEntity))
    {
        registry.destroy(ctx->textSubEntity);
        ctx->textSubEntity = entt::null;
    }
    if (ctx->textSubAltEntity != entt::null && registry.valid(ctx->textSubAltEntity))
    {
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

    aegis::render::cleanup3DView();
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
    ctx.choreographyFrame = 0;

    setBrightness(3, -16);

    switch (ctx.activeScene->kind())
    {
    case P3D::Scene::SceneKind_Splash:
    {
        videoSetMode(MODE_3_2D);
        videoSetModeSub(MODE_0_2D);
        vramSetBankA(VRAM_A_MAIN_BG_0x06000000);
        vramSetBankD(VRAM_D_MAIN_BG_0x06020000);
        vramSetBankC(VRAM_C_SUB_BG);
        bgExtPaletteEnable();
        bgExtPaletteEnableSub();

        int bgMain = bgInit(2, BgType_Text8bpp, BgSize_T_256x256, 10, 3);
        int bgSub = bgInitSub(1, BgType_Text8bpp, BgSize_T_256x256, 1, 2);
        bgSetPriority(bgMain, 0);
        bgSetPriority(bgSub, 0);

        if (const auto* sp = ctx.activeScene->splash())
        {
            ctx.splashFramesRemaining = sp->hold_frames();
            if (sp->main_bg())
            {
                GraphicAsset g = graphics.loadGraphic(sp->main_bg()->str());
                if (g.tiles)
                {
                    dmaCopy(g.tiles, bgGetGfxPtr(bgMain), g.tilesLen);
                    if (g.map)
                        dmaCopy(g.map, bgGetMapPtr(bgMain), g.mapLen);
                    vramSetBankE(VRAM_E_LCD);
                    if (g.pal)
                        dmaCopy(g.pal, &VRAM_E_EXT_PALETTE[2][0], g.palLen);
                    vramSetBankE(VRAM_E_BG_EXT_PALETTE);
                }
                graphics.unloadGraphic(g);
            }
            if (sp->sub_bg())
            {
                GraphicAsset g = graphics.loadGraphic(sp->sub_bg()->str());
                if (g.tiles)
                {
                    dmaCopy(g.tiles, bgGetGfxPtr(bgSub), g.tilesLen);
                    if (g.map)
                        dmaCopy(g.map, bgGetMapPtr(bgSub), g.mapLen);
                    vramSetBankH(VRAM_H_LCD);
                    if (g.pal)
                        dmaCopy(g.pal, &VRAM_H_EXT_PALETTE[1][0], g.palLen);
                    vramSetBankH(VRAM_H_SUB_BG_EXT_PALETTE);
                }
                graphics.unloadGraphic(g);
            }
        }
        setBrightness(3, 0);
        break;
    }
    case P3D::Scene::SceneKind_Video:
    {
        if (const auto* vid = ctx.activeScene->video(); vid && vid->filename())
        {
            VideoController::getInstance()->init(
                vid->filename()->str(), ae::q20_12_t::from_raw_value(vid->fps_raw()), &registry);
            setBrightness(1, 0);
            setBrightness(2, -16);
        }
        break;
    }
    case P3D::Scene::SceneKind_Intro:
    {
        setupSubTextAndUI(registry, ctx);
        if (const auto* intro = ctx.activeScene->intro())
        {
            playSceneBgm(registry, intro->bgm_type(), intro->bgm_id());
        }
        setBrightness(3, 0);
        break;
    }
    case P3D::Scene::SceneKind_MainMenu:
    {
        setupSubTextAndUI(registry, ctx);
        loadInitialUIScreens(registry, ctx.activeScene);
        showUIScreen(registry, "main_menu");
        if (const auto* mm = ctx.activeScene->main_menu())
        {
            playSceneBgm(registry, mm->bgm_type(), mm->bgm_id());
        }
        setBrightness(3, 0);
        break;
    }
    case P3D::Scene::SceneKind_SignContract:
    {
        setupSubTextAndUI(registry, ctx);
        loadInitialUIScreens(registry, ctx.activeScene);
        showUIScreen(registry, "sign_contract");
        if (const auto* sc = ctx.activeScene->sign_contract())
        {
            playSceneBgm(registry, sc->bgm_type(), sc->bgm_id());
        }
        setBrightness(3, 0);
        break;
    }
    case P3D::Scene::SceneKind_Overworld:
    {
        setupOverworld(registry, ctx, ctx.activeScene->overworld());
        setBrightness(3, 0);
        break;
    }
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
    {
        if (const auto* sp = ctx->activeScene->splash())
        {
            --ctx->splashFramesRemaining;
            if (ctx->splashFramesRemaining <= 0 || (systemKeysDown & (KEY_A | KEY_START)) != 0)
            {
                if (sp->next_scene())
                {
                    requestSceneTransition(registry, sp->next_scene()->str());
                }
            }
        }
        break;
    }
    case P3D::Scene::SceneKind_Video:
    {
        if (const auto* vid = ctx->activeScene->video())
        {
            auto* ctrl = VideoController::getInstance();
            const bool skip = vid->skippable() && (systemKeysDown & (KEY_A | KEY_START | KEY_TOUCH)) != 0;
            if (skip || ctrl->update() == VideoPlaybackState::Finished)
            {
                ctrl->stopInternalAudio();
                if (vid->next_scene())
                {
                    requestSceneTransition(registry, vid->next_scene()->str());
                }
            }
        }
        break;
    }
    case P3D::Scene::SceneKind_Intro:
    {
        // Lightweight hardware choreography tick (REG_BLDALPHA pulse)
        ++ctx->choreographyFrame;
        if (const auto* intro = ctx->activeScene->intro())
        {
            if ((systemKeysDown & (KEY_A | KEY_START | KEY_TOUCH)) != 0 && intro->next_scene())
            {
                requestSceneTransition(registry, intro->next_scene()->str());
            }
        }
        break;
    }
    case P3D::Scene::SceneKind_MainMenu:
    {
        ++ctx->choreographyFrame;
        if ((systemKeysDown & KEY_A) != 0)
        {
            if (const auto* mm = ctx->activeScene->main_menu())
            {
                int sel = 0;
                if (auto* listW = findUIWidget(registry, "main_menu", "main_menu_list"))
                {
                    if (auto* list = etl::get_if<UIList>(&listW->data()))
                    {
                        sel = list->selectedIndex;
                    }
                }
                const auto* target = (sel == 1) ? mm->load_game_scene() : mm->new_game_scene();
                if (target)
                {
                    requestSceneTransition(registry, target->str());
                }
            }
        }
        break;
    }
    case P3D::Scene::SceneKind_SignContract:
    {
        if (const auto* sc = ctx->activeScene->sign_contract())
        {
            if ((systemKeysDown & KEY_START) != 0 && sc->next_scene())
            {
                requestSceneTransition(registry, sc->next_scene()->str());
            }
        }
        break;
    }
    case P3D::Scene::SceneKind_Overworld:
    {
        updateOverworld(registry, *ctx, ctx->activeScene->overworld());
        break;
    }
    }
}

} // namespace p3d
