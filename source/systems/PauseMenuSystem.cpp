/**
 * @file    PauseMenuSystem.cpp
 * @brief   Implements the hierarchical pause menu, selector jiggle animation, and debug tools.
 * @author  Nolan Kolb (TrueGiles / themoonwalker8692)
 */

#include "systems/PauseMenuSystem.hpp"
#include "Scene.hpp"
#include "components/ModelAnimator.hpp"
#include "core/Globals.hpp"
#include "data/AudioDb.hpp"
#include "hal/Input.hpp"
#include "systems/AudioSystem.hpp"
#include "systems/ModelAnimatorSystem.hpp"
#include "systems/SaveSystem.hpp"
#include "types/P3DAudioTypes.hpp"
#include "ui/UI.hpp"

#include <etl/array.h>

namespace p3d
{
namespace
{
constexpr etl::array<const char*, 8> ROOT_OPTIONS = {
    "DEBUG", "SKILL", "ITEM", "PERSONA", "EQUIP", "STATUS", "S.LINK", "SYSTEM"};
constexpr etl::array<PauseMenuId, 8> ROOT_SUBMENUS = {
    PauseMenuId::DEBUG,
    PauseMenuId::SKILL,
    PauseMenuId::ITEM,
    PauseMenuId::PERSONA,
    PauseMenuId::EQUIP,
    PauseMenuId::STATUS,
    PauseMenuId::S_LINK,
    PauseMenuId::SYSTEM,
};

constexpr etl::array<const char*, 8> VIEW_OPTIONS = {
    "DisclaimerView",
    "IntroView",
    "MainMenuView",
    "IwatodaiDormView",
    "IwatodaiStreetView",
    "StationView",
    "SignContractView",
    "PaulowniaMallView",
};

constexpr etl::array<const char*, 8> VIEW_SCENES = {
    "scenes/disclaimer.bin",
    "scenes/intro.bin",
    "scenes/main_menu.bin",
    "scenes/iwatodai_dorm.bin",
    "scenes/iwatodai_streets.bin",
    "scenes/station.bin",
    "scenes/sign_contract.bin",
    "scenes/paulownia_mall.bin",
};

constexpr etl::array<const char*, 3> CUTSCENE_OPTIONS = {"IntroVideo", "Cutscene1", "Cutscene2"};
constexpr etl::array<const char*, 3> CUTSCENE_SCENES = {
    "scenes/intro_video.bin", "scenes/cutscene_1.bin", "scenes/cutscene_2.bin"};

constexpr etl::array<const char*, 4> MUSIC_OPTIONS = {"Battle", "Location", "Menu", "Other"};
constexpr etl::array<const char*, 1> BATTLE_MUSIC_OPTIONS = {"Mass Destruction"};
constexpr etl::array<const char*, 4> LOCATION_MUSIC_OPTIONS = {
    "Iwatodai Dorm", "Changing Seasons", "Color Your Night", "Paulownia Mall"};
constexpr etl::array<const char*, 3> MENU_MUSIC_OPTIONS = {"Mistic", "Tightrope", "Aria of the Soul"};
constexpr etl::array<const char*, 5> OTHER_MUSIC_OPTIONS = {
    "After the Battle",
    "Because I Will Protect You",
    "Club Escapade Nouveau MetalMoth Remix",
    "Peace",
    "Want To Be Close",
};

constexpr etl::array<const char*, 9> PARTY_OPTIONS = {
    "Makoto", "Yukari", "Junpei", "Akihiko", "Mitsuru", "Aigis", "Ken", "Koromaru", "Shinjiro"};
constexpr etl::array<const char*, 2> SKILL_ACTIONS = {"Skill 1", "Skill 2"};
constexpr etl::array<const char*, 3> ITEM_OPTIONS = {"Life Stone", "Medicine", "Bead"};
constexpr etl::array<const char*, 3> PERSONA_OPTIONS = {"Jack Frost", "Black Frost", "King Frost"};
constexpr etl::array<const char*, 3> SLINK_OPTIONS = {"Fool", "Magician", "Emperor"};
constexpr etl::array<const char*, 6> SYSTEM_OPTIONS = {
    "Tutorial", "Config", "Dictionary", "Load Data", "Save Data", "Return to Title"};

constexpr etl::array<const char*, 25> CHARACTER_ANIM_OPTIONS = {
    "Auto Anim", "0000", "0001", "0002", "0003", "0004", "0005", "0006", "0007", "0008", "0009", "0010", "0011",
    "0012",      "0013", "0014", "0015", "0016", "0017", "0018", "0019", "0020", "0021", "0022", "root"};

constexpr etl::array<const char*, 4> SELECTOR_IDS = {"pause_sel_0", "pause_sel_1", "pause_sel_2", "pause_sel_3"};

void updateCameraLabel(entt::registry& registry, PauseMenuContext& ctx)
{
    switch (getCameraSystem(registry).getMode())
    {
    case CameraMode::FOLLOW:
        ctx.cameraOptionLabel = "Camera: Follow";
        break;
    case CameraMode::STATIC:
        ctx.cameraOptionLabel = "Camera: Static";
        break;
    case CameraMode::CCTV:
        ctx.cameraOptionLabel = "Camera: CCTV";
        break;
    case CameraMode::FREE:
        ctx.cameraOptionLabel = "Camera: Free";
        break;
    case CameraMode::PATH:
        ctx.cameraOptionLabel = "Camera: Path";
        break;
    default:
        ctx.cameraOptionLabel = "Camera: ?";
        break;
    }
}

void updateSelectorSprites(entt::registry& registry, const PauseMenuContext& ctx)
{
    auto* listW = findUIWidget(registry, "pause_menu", "pause_list");
    if (!listW)
    {
        return;
    }
    const auto* list = etl::get_if<UIList>(&listW->data());
    if (!list)
    {
        return;
    }

    const int visibleRow = list->selectedIndex - list->scrollOffset;
    const int offsetY = list->lineSpacing * visibleRow + static_cast<int>(ctx.jiggleOffsetY);

    for (const char* id : SELECTOR_IDS)
    {
        if (auto* w = findUIWidget(registry, "pause_menu", id))
        {
            if (auto* sp = etl::get_if<UISprite>(&w->data()))
            {
                sp->offsetY = offsetY;
            }
        }
    }
}

void triggerSelectorJiggle(entt::registry& registry, PauseMenuContext& ctx)
{
    ctx.jiggleHandle.cancel();
    ctx.jiggleOffsetY = ae::q20_12_t{0};
    ctx.jiggleWasActive = false;

    auto* tree = getUIScreenTree(registry, "pause_menu");
    if (!tree)
    {
        return;
    }

    auto& anim = tree->animator_;
    ctx.jiggleHandle = anim.sequence()
                           .append(anim.animate(ctx.jiggleOffsetY)
                                       .from(ae::q20_12_t{0})
                                       .to(ae::q20_12_t{-2})
                                       .duration(40)
                                       .ease(UIEase::OUT_QUAD)
                                       .build())
                           .append(anim.animate(ctx.jiggleOffsetY)
                                       .from(ae::q20_12_t{-2})
                                       .to(ae::q20_12_t{2})
                                       .duration(70)
                                       .ease(UIEase::IN_OUT_QUAD)
                                       .build())
                           .append(anim.animate(ctx.jiggleOffsetY)
                                       .from(ae::q20_12_t{2})
                                       .to(ae::q20_12_t{-1})
                                       .duration(50)
                                       .ease(UIEase::IN_OUT_QUAD)
                                       .build())
                           .append(anim.animate(ctx.jiggleOffsetY)
                                       .from(ae::q20_12_t{-1})
                                       .to(ae::q20_12_t{0})
                                       .duration(40)
                                       .ease(UIEase::OUT_QUAD)
                                       .build())
                           .start();
}

void markPauseLabelsDirty(entt::registry& registry)
{
    static constexpr etl::array<const char*, 5> LABEL_IDS = {
        "pause_desc", "pause_yen", "pause_persona", "pause_arcana", "pause_level"};
    for (const char* id : LABEL_IDS)
    {
        if (auto* w = findUIWidget(registry, "pause_menu", id))
        {
            if (auto* lbl = etl::get_if<UILabel>(&w->data()))
            {
                lbl->dirty = true;
            }
        }
    }
    if (auto* listW = findUIWidget(registry, "pause_menu", "pause_list"))
    {
        if (auto* list = etl::get_if<UIList>(&listW->data()))
        {
            list->dirty = true;
        }
    }
}

void applyPauseMenu(
    entt::registry& registry, PauseMenuContext& ctx, PauseMenuId id, int selectedIndex = 0, int scrollOffset = 0)
{
    ctx.currentMenu = id;
    auto* listW = findUIWidget(registry, "pause_menu", "pause_list");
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
    auto pushAll = [&](const auto& arr)
    {
        for (const char* s : arr)
        {
            if (!list->items.full())
            {
                list->items.push_back(etl::string_view(s));
            }
        }
    };

    switch (id)
    {
    case PauseMenuId::ROOT:
        pushAll(ROOT_OPTIONS);
        break;
    case PauseMenuId::DEBUG:
        updateCameraLabel(registry, ctx);
        list->items.push_back("Switch View");
        list->items.push_back("Play Cutscene");
        list->items.push_back("Toggle Billboards");
        list->items.push_back("Toggle Debug Print");
        list->items.push_back("Play Music");
        list->items.push_back("Play Animations");
        list->items.push_back(etl::string_view(ctx.cameraOptionLabel));
        break;
    case PauseMenuId::VIEW:
        pushAll(VIEW_OPTIONS);
        break;
    case PauseMenuId::CUTSCENE:
        pushAll(CUTSCENE_OPTIONS);
        break;
    case PauseMenuId::MUSIC:
        pushAll(MUSIC_OPTIONS);
        break;
    case PauseMenuId::BATTLE_MUSIC:
        pushAll(BATTLE_MUSIC_OPTIONS);
        break;
    case PauseMenuId::LOCATION_MUSIC:
        pushAll(LOCATION_MUSIC_OPTIONS);
        break;
    case PauseMenuId::MENU_MUSIC:
        pushAll(MENU_MUSIC_OPTIONS);
        break;
    case PauseMenuId::OTHER_MUSIC:
        pushAll(OTHER_MUSIC_OPTIONS);
        break;
    case PauseMenuId::CHARACTER_ANIM:
        pushAll(CHARACTER_ANIM_OPTIONS);
        break;
    case PauseMenuId::SKILL:
    case PauseMenuId::EQUIP:
    case PauseMenuId::STATUS:
        pushAll(PARTY_OPTIONS);
        break;
    case PauseMenuId::SKILLS_LIST:
        pushAll(SKILL_ACTIONS);
        break;
    case PauseMenuId::ITEM:
        pushAll(ITEM_OPTIONS);
        break;
    case PauseMenuId::PERSONA:
        pushAll(PERSONA_OPTIONS);
        break;
    case PauseMenuId::S_LINK:
        pushAll(SLINK_OPTIONS);
        break;
    case PauseMenuId::SYSTEM:
        pushAll(SYSTEM_OPTIONS);
        break;
    }

    list->selectedIndex = selectedIndex;
    list->scrollOffset = scrollOffset;
    list->active = true;
    list->dirty = true;
    updateSelectorSprites(registry, ctx);
}

void pushPauseMenu(entt::registry& registry, PauseMenuContext& ctx, PauseMenuId nextId)
{
    int prevSelected = 0;
    int prevScroll = 0;
    if (auto* listW = findUIWidget(registry, "pause_menu", "pause_list"))
    {
        if (auto* list = etl::get_if<UIList>(&listW->data()))
        {
            prevSelected = list->selectedIndex;
            prevScroll = list->scrollOffset;
        }
    }
    if (!ctx.menuStack.full())
    {
        ctx.menuStack.push(PauseMenuFrame{ctx.currentMenu, prevSelected, prevScroll});
    }
    applyPauseMenu(registry, ctx, nextId, 0, 0);
}

void playPauseMusic(entt::registry& registry, AudioType type, int audioId)
{
    aegis::audio::stopAudio(registry);
    aegis::audio::registerAudio(registry,
                                getAudioFilepath(registry, type, audioId),
                                getLoopStart(registry, type, audioId),
                                getLoopEnd(registry, type, audioId));
    aegis::audio::playAudio();
}

void showPauseAlert(entt::registry& registry, etl::string_view message, int frames = 120)
{
    if (auto* listW = findUIWidget(registry, "pause_menu", "pause_list"))
    {
        if (auto* list = etl::get_if<UIList>(&listW->data()))
        {
            showUIListAlert(*list, message, frames);
        }
    }
}

void transitionFromPause(entt::registry& registry, const char* sceneRelPath)
{
    consumeUIKeys(registry,
                  aegis::hal::keyBit(aegis::hal::Key::A) | aegis::hal::keyBit(aegis::hal::Key::B) |
                      aegis::hal::keyBit(aegis::hal::Key::X));
    aegis::audio::pauseAudio();
    closePauseMenu(registry);
    requestSceneTransition(registry, sceneRelPath, 2048);
}
} // namespace

void PauseMenuContext::onMove(int)
{
    if (!reg)
    {
        return;
    }
    triggerSelectorJiggle(*reg, *this);
    updateSelectorSprites(*reg, *this);
}

void PauseMenuContext::onSelect(int selected)
{
    if (!reg)
    {
        return;
    }
    entt::registry& registry = *reg;

    switch (currentMenu)
    {
    case PauseMenuId::ROOT:
        if (selected >= 0 && selected < static_cast<int>(ROOT_SUBMENUS.size()))
        {
            pushPauseMenu(registry, *this, ROOT_SUBMENUS[static_cast<std::size_t>(selected)]);
        }
        break;

    case PauseMenuId::DEBUG:
        switch (selected)
        {
        case 0:
            pushPauseMenu(registry, *this, PauseMenuId::VIEW);
            break;
        case 1:
            pushPauseMenu(registry, *this, PauseMenuId::CUTSCENE);
            break;
        case 2:
            Globals::enableBillboards = !Globals::enableBillboards;
            showPauseAlert(registry, Globals::enableBillboards ? "Billboards: ON" : "Billboards: OFF", 90);
            break;
        case 3:
            Globals::enableDebugPrint = !Globals::enableDebugPrint;
            showPauseAlert(registry, Globals::enableDebugPrint ? "Debug Print: ON" : "Debug Print: OFF", 90);
            break;
        case 4:
            pushPauseMenu(registry, *this, PauseMenuId::MUSIC);
            break;
        case 5:
            pushPauseMenu(registry, *this, PauseMenuId::CHARACTER_ANIM);
            break;
        case 6:
        {
            static constexpr etl::array<CameraMode, 4> CAMERA_MODES = {
                CameraMode::FREE, CameraMode::STATIC, CameraMode::CCTV, CameraMode::FOLLOW};
            CameraSystem& cam = getCameraSystem(registry);
            const CameraMode cur = cam.getMode();
            if (cur == CameraMode::PATH)
            {
                cam.setMode(CameraMode::FOLLOW);
            }
            else
            {
                std::size_t idx = 0;
                for (std::size_t i = 0; i < CAMERA_MODES.size(); ++i)
                {
                    if (CAMERA_MODES[i] == cur)
                    {
                        idx = (i + 1) % CAMERA_MODES.size();
                        break;
                    }
                }
                cam.setMode(CAMERA_MODES[idx]);
            }
            int prevSel = selected;
            int prevScr = 0;
            if (auto* lw = findUIWidget(registry, "pause_menu", "pause_list"))
            {
                if (auto* l = etl::get_if<UIList>(&lw->data()))
                {
                    prevScr = l->scrollOffset;
                }
            }
            applyPauseMenu(registry, *this, PauseMenuId::DEBUG, prevSel, prevScr);
            break;
        }
        default:
            break;
        }
        break;

    case PauseMenuId::VIEW:
        if (selected >= 0 && selected < static_cast<int>(VIEW_SCENES.size()))
        {
            transitionFromPause(registry, VIEW_SCENES[selected]);
        }
        break;

    case PauseMenuId::CUTSCENE:
        if (selected >= 0 && selected < static_cast<int>(CUTSCENE_SCENES.size()))
        {
            transitionFromPause(registry, CUTSCENE_SCENES[selected]);
        }
        break;

    case PauseMenuId::MUSIC:
        switch (selected)
        {
        case 0:
            pushPauseMenu(registry, *this, PauseMenuId::BATTLE_MUSIC);
            break;
        case 1:
            pushPauseMenu(registry, *this, PauseMenuId::LOCATION_MUSIC);
            break;
        case 2:
            pushPauseMenu(registry, *this, PauseMenuId::MENU_MUSIC);
            break;
        case 3:
            pushPauseMenu(registry, *this, PauseMenuId::OTHER_MUSIC);
            break;
        default:
            break;
        }
        break;

    case PauseMenuId::BATTLE_MUSIC:
        playPauseMusic(registry, AudioType::BATTLE, static_cast<int>(BattleAudio::MASS_DESTRUCTION));
        break;

    case PauseMenuId::LOCATION_MUSIC:
        if (selected >= 0 && selected < 4)
        {
            playPauseMusic(registry, AudioType::LOCATION, selected);
        }
        break;

    case PauseMenuId::MENU_MUSIC:
        if (selected >= 0 && selected < 3)
        {
            playPauseMusic(registry, AudioType::MENU, selected);
        }
        break;

    case PauseMenuId::OTHER_MUSIC:
        if (selected >= 0 && selected < 5)
        {
            playPauseMusic(registry, AudioType::OTHER, selected);
        }
        break;

    case PauseMenuId::CHARACTER_ANIM:
    {
        if (selected == 0)
        {
            Globals::enableCharacterAnim = !Globals::enableCharacterAnim;
        }
        else if (selected >= 1 && selected <= 24)
        {
            for (auto [entity, animator] : registry.view<aegis::components::ModelAnimator>().each())
            {
                (void)entity;
                aegis::modelAnimator::switchAnimation(animator, static_cast<uint8_t>(selected - 1), true);
            }
            Globals::enableCharacterAnim = false;
        }
        break;
    }

    case PauseMenuId::SKILL:
        pushPauseMenu(registry, *this, PauseMenuId::SKILLS_LIST);
        break;

    case PauseMenuId::SKILLS_LIST:
    case PauseMenuId::ITEM:
    case PauseMenuId::PERSONA:
    case PauseMenuId::EQUIP:
    case PauseMenuId::STATUS:
    case PauseMenuId::S_LINK:
        showPauseAlert(registry, "Function not available", 120);
        break;

    case PauseMenuId::SYSTEM:
        if (selected == 4) // Save Data
        {
            aegis::save::writeSave(&saveData);
            showPauseAlert(registry, "Game saved!", 120);
        }
        else if (selected == 5) // Return to Title
        {
            transitionFromPause(registry, "scenes/intro.bin");
        }
        else
        {
            showPauseAlert(registry, "Function not available", 120);
        }
        break;
    }
}

void PauseMenuContext::onCancel()
{
    if (!reg)
    {
        return;
    }
    entt::registry& registry = *reg;
    if (!menuStack.empty())
    {
        const PauseMenuFrame prev = menuStack.top();
        menuStack.pop();
        applyPauseMenu(registry, *this, prev.id, prev.selectedIndex, prev.scrollOffset);
    }
    else
    {
        consumeUIKeys(registry, aegis::hal::keyBit(aegis::hal::Key::X) | aegis::hal::keyBit(aegis::hal::Key::B));
        closePauseMenu(registry);
    }
}

void PauseMenuContext::onAlertDismissed()
{
    if (!reg)
    {
        return;
    }
    markPauseLabelsDirty(*reg);
}

void openPauseMenu(entt::registry& registry)
{
    auto& ctx = registry.ctx().contains<PauseMenuContext>() ? registry.ctx().get<PauseMenuContext>()
                                                            : registry.ctx().emplace<PauseMenuContext>();
    ctx.reg = &registry;
    ctx.active = true;
    ctx.menuStack.clear();
    ctx.jiggleHandle.cancel();
    ctx.jiggleOffsetY = ae::q20_12_t{0};
    ctx.jiggleWasActive = false;

    hideUIScreen(registry, "menu_hud");
    showUIScreen(registry, "pause_menu");

    if (auto* listW = findUIWidget(registry, "pause_menu", "pause_list"))
    {
        if (auto* list = etl::get_if<UIList>(&listW->data()))
        {
            list->onMove = etl::delegate<void(int)>::create<PauseMenuContext, &PauseMenuContext::onMove>(ctx);
            list->onSelect = etl::delegate<void(int)>::create<PauseMenuContext, &PauseMenuContext::onSelect>(ctx);
            list->onCancel = etl::delegate<void()>::create<PauseMenuContext, &PauseMenuContext::onCancel>(ctx);
            list->onAlertDismissed =
                etl::delegate<void()>::create<PauseMenuContext, &PauseMenuContext::onAlertDismissed>(ctx);
        }
    }

    applyPauseMenu(registry, ctx, PauseMenuId::ROOT, 0, 0);
    markPauseLabelsDirty(registry);
}

void closePauseMenu(entt::registry& registry)
{
    if (auto* ctx = registry.ctx().find<PauseMenuContext>())
    {
        ctx->jiggleHandle.cancel();
        ctx->jiggleOffsetY = ae::q20_12_t{0};
        ctx->jiggleWasActive = false;
        ctx->menuStack.clear();
        ctx->active = false;
    }
    hideUIScreen(registry, "pause_menu");
    showUIScreen(registry, "menu_hud");
}

bool isPauseMenuActive(const entt::registry& registry)
{
    const auto* ctx = registry.ctx().find<PauseMenuContext>();
    return ctx != nullptr && ctx->active;
}

void pauseMenuSystem(entt::registry& registry)
{
    auto* ctx = registry.ctx().find<PauseMenuContext>();
    if (!ctx || !ctx->active)
    {
        return;
    }

    const bool jiggleActive = ctx->jiggleHandle.isValid();
    if (jiggleActive || ctx->jiggleWasActive)
    {
        if (!jiggleActive)
        {
            ctx->jiggleOffsetY = ae::q20_12_t{0};
        }
        updateSelectorSprites(registry, *ctx);
        ctx->jiggleWasActive = jiggleActive;
    }

    bool alertActive = false;
    if (auto* listW = findUIWidget(registry, "pause_menu", "pause_list"))
    {
        if (const auto* list = etl::get_if<UIList>(&listW->data()))
        {
            alertActive = (list->alertFrames > 0);
        }
    }

    const auto* uiCtx = registry.ctx().find<UIContext>();
    const std::uint32_t keysDown = uiCtx ? uiCtx->keysDown : 0u;
    if (!alertActive && (keysDown & aegis::hal::keyBit(aegis::hal::Key::X)) != 0)
    {
        aegis::audio::playSFX(static_cast<SFXId>(SFX::SFX_0), 255, 128);
        consumeUIKeys(registry, aegis::hal::keyBit(aegis::hal::Key::X) | aegis::hal::keyBit(aegis::hal::Key::B));
        closePauseMenu(registry);
    }
}

} // namespace p3d
