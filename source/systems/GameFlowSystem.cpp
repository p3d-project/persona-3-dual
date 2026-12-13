/**
 * @file    GameFlowSystem.cpp
 * @brief   Implements Persona 3 Dual game flow events, MainMenu, MenuHUD, and SignContract bindings.
 * @author  Taha Rashid (TheBossT910 / thebosst)
 */

#include "systems/GameFlowSystem.hpp"
#include "Scene.hpp"
#include "components/Movement.hpp"
#include "components/TextLayer.hpp"
#include "core/Globals.hpp"
#include "systems/AudioSystem.hpp"
#include "systems/BattleSystem.hpp"
#include "systems/DialogueSystem.hpp"
#include "systems/MovementSystem.hpp"
#include "systems/PauseMenuSystem.hpp"
#include "systems/SaveSystem.hpp"
#include "systems/Systems.hpp"
#include "systems/TextSystem.hpp"
#include "ui/UI.hpp"
#include "utils/IOUtils.hpp"

#include <cstdio>
#include <cstring>
#include <etl/array.h>
#include <etl/stack.h>
#include <etl/string.h>

namespace p3d
{
namespace
{
enum class MainMenuId : uint8_t
{
    ROOT = 0,
    LOAD_GAME,
    SETTINGS,
};

struct MainMenuFrame
{
    MainMenuId id = MainMenuId::ROOT;
    int selectedIndex = 0;
    int scrollOffset = 0;
};

struct GameFlowContext
{
    entt::registry* reg = nullptr;
    MainMenuId currentMenu = MainMenuId::ROOT;
    etl::stack<MainMenuFrame, 5> menuStack;
    etl::string<24> versionString;

    void applyMainMenu(MainMenuId id, int selectedIndex = 0, int scrollOffset = 0)
    {
        currentMenu = id;
        auto* listW = findUIWidget(*reg, "main_menu", "main_menu_list");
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
        if (id == MainMenuId::ROOT)
        {
            list->items.push_back("Load Game");
            list->items.push_back("Settings");
            list->items.push_back("Return to Title");
        }
        else if (id == MainMenuId::LOAD_GAME)
        {
            list->items.push_back("Start Game");
            list->items.push_back("Iwatodai Dorm");
            list->items.push_back("Iwatodai Streets");
            list->items.push_back("Station");
            list->items.push_back("Paulownia Mall");
            list->items.push_back("Sign Contract");
        }
        else if (id == MainMenuId::SETTINGS)
        {
            list->items.push_back(etl::string_view(versionString.data(), versionString.size()));
        }

        list->selectedIndex = selectedIndex;
        list->scrollOffset = scrollOffset;
        list->active = true;
        list->dirty = true;
    }

    void pushMainMenu(MainMenuId nextId)
    {
        int prevSelected = 0;
        int prevScroll = 0;
        if (auto* listW = findUIWidget(*reg, "main_menu", "main_menu_list"))
        {
            if (auto* list = etl::get_if<UIList>(&listW->data()))
            {
                prevSelected = list->selectedIndex;
                prevScroll = list->scrollOffset;
            }
        }
        if (!menuStack.full())
        {
            menuStack.push(MainMenuFrame{currentMenu, prevSelected, prevScroll});
        }
        applyMainMenu(nextId, 0, 0);
    }

    void onMainMenuSelect(int selected)
    {
        if (currentMenu == MainMenuId::ROOT)
        {
            if (selected == 0)
            {
                pushMainMenu(MainMenuId::LOAD_GAME);
            }
            else if (selected == 1)
            {
                pushMainMenu(MainMenuId::SETTINGS);
            }
            else if (selected == 2)
            {
                aegis::audio::pauseAudio();
                requestSceneTransition(*reg, "scenes/intro.bin", 3277);
            }
        }
        else if (currentMenu == MainMenuId::LOAD_GAME)
        {
            static constexpr etl::array<const char*, 6> LEVEL_SCENES = {
                "scenes/cutscene_1.bin",
                "scenes/iwatodai_dorm.bin",
                "scenes/iwatodai_streets.bin",
                "scenes/station.bin",
                "scenes/paulownia_mall.bin",
                "scenes/sign_contract.bin",
            };
            if (selected >= 0 && selected < static_cast<int>(LEVEL_SCENES.size()))
            {
                aegis::audio::pauseAudio();
                requestSceneTransition(*reg, LEVEL_SCENES[static_cast<std::size_t>(selected)], 3277);
            }
        }
    }

    void onMainMenuCancel()
    {
        if (!menuStack.empty())
        {
            const MainMenuFrame prev = menuStack.top();
            menuStack.pop();
            applyMainMenu(prev.id, prev.selectedIndex, prev.scrollOffset);
        }
        else
        {
            aegis::audio::pauseAudio();
            requestSceneTransition(*reg, "scenes/intro.bin", 3277);
        }
    }

    void onHudPauseTouch(int, int)
    {
        if (!isDialogueActive(*reg) && !isBattleActive(*reg) && !isPauseMenuActive(*reg))
        {
            openPauseMenu(*reg);
        }
    }

    void onContractConfirm(etl::string_view lastName, etl::string_view firstName)
    {
        std::memset(saveData.lastName, ' ', sizeof(saveData.lastName));
        if (!lastName.empty())
        {
            const std::size_t len =
                lastName.size() < sizeof(saveData.lastName) ? lastName.size() : sizeof(saveData.lastName);
            std::memcpy(saveData.lastName, lastName.data(), len);
        }
        std::memset(saveData.firstName, ' ', sizeof(saveData.firstName));
        if (!firstName.empty())
        {
            const std::size_t len =
                firstName.size() < sizeof(saveData.firstName) ? firstName.size() : sizeof(saveData.firstName);
            std::memcpy(saveData.firstName, firstName.data(), len);
        }
        aegis::save::writeSave(&saveData);
        aegis::audio::stopSFX();
        aegis::audio::pauseAudio();
        requestSceneTransition(*reg, "scenes/cutscene_2.bin", 3482);
    }
};

bool isAnyModalActive(const entt::registry& registry)
{
    return isDialogueActive(registry) || isBattleActive(registry) || isPauseMenuActive(registry);
}

void bindMainMenuUI(entt::registry& registry, GameFlowContext& ctx)
{
    char buf[24];
    std::snprintf(buf,
                  sizeof(buf),
                  "Version %u.%u.%u",
                  static_cast<unsigned>(GAME_VERSION.majorVersion),
                  static_cast<unsigned>(GAME_VERSION.minorVersion),
                  static_cast<unsigned>(GAME_VERSION.patchVersion));
    ctx.versionString = buf;
    ctx.menuStack.clear();
    ctx.applyMainMenu(MainMenuId::ROOT, 0, 0);

    if (auto* listW = findUIWidget(registry, "main_menu", "main_menu_list"))
    {
        if (auto* list = etl::get_if<UIList>(&listW->data()))
        {
            list->onSelect = etl::delegate<void(int)>::create<GameFlowContext, &GameFlowContext::onMainMenuSelect>(ctx);
            list->onCancel = etl::delegate<void()>::create<GameFlowContext, &GameFlowContext::onMainMenuCancel>(ctx);
        }
    }
}

void bindMenuHudUI(entt::registry& registry, GameFlowContext& ctx)
{
    if (auto* touchW = findUIWidget(registry, "menu_hud", "hud_pause_touch"))
    {
        if (auto* ta = etl::get_if<UITouchArea>(&touchW->data()))
        {
            ta->onTouch =
                etl::delegate<void(int, int)>::create<GameFlowContext, &GameFlowContext::onHudPauseTouch>(ctx);
        }
    }
}

void bindSignContractUI(entt::registry& registry, GameFlowContext& ctx)
{
    if (auto* neW = findUIWidget(registry, "sign_contract", "contract_name_entry"))
    {
        if (auto* ne = etl::get_if<UINameEntry>(&neW->data()))
        {
            ne->loadNames(saveData.lastName, saveData.firstName);
            ne->onConfirm = etl::delegate<void(
                etl::string_view, etl::string_view)>::create<GameFlowContext, &GameFlowContext::onContractConfirm>(ctx);
        }
    }
}

void renderOverworldDebugPrint(entt::registry& registry)
{
    if (!Globals::enableDebugPrint || isAnyModalActive(registry))
    {
        return;
    }
    if ((frame % 60) != 30)
    {
        return;
    }

    auto* uiCtx = registry.ctx().find<UIContext>();
    if (!uiCtx || !uiCtx->textSub)
    {
        return;
    }

    aegis::components::Movement* movement = nullptr;
    for (auto [entity, mov] : registry.view<aegis::components::Movement>().each())
    {
        movement = &mov;
        break;
    }
    if (!movement)
    {
        return;
    }

    aegis::text::clearArea(*uiCtx->textSub, 4, 120, 196, 68);
    char line[64];
    const CharacterPosition pos = aegis::movement::getPosition(*movement);
    std::snprintf(line,
                  sizeof(line),
                  "Pos: %d, %d, %d",
                  static_cast<int>(pos.x),
                  static_cast<int>(pos.y),
                  static_cast<int>(pos.z));
    aegis::text::drawText(*uiCtx->textSub, line, 4, 122, TextColor::WHITE);

    std::snprintf(line,
                  sizeof(line),
                  "Tile: %d  Frm: %d",
                  static_cast<int>(aegis::movement::getCurrentTile(*movement)),
                  static_cast<int>(frame));
    aegis::text::drawText(*uiCtx->textSub, line, 4, 138, TextColor::WHITE);
}
} // namespace

void initGameFlow(entt::registry& registry)
{
    auto& ctx = registry.ctx().contains<GameFlowContext>() ? registry.ctx().get<GameFlowContext>()
                                                           : registry.ctx().emplace<GameFlowContext>();
    ctx.reg = &registry;
    setSceneModalPredicate(registry, &isAnyModalActive);
}

void gameFlowSystem(entt::registry& registry)
{
    auto& ctx = registry.ctx().contains<GameFlowContext>() ? registry.ctx().get<GameFlowContext>()
                                                           : registry.ctx().emplace<GameFlowContext>();
    ctx.reg = &registry;

    auto& renderSettings = getSceneRenderSettings(registry);
    renderSettings.enableBillboards = Globals::enableBillboards;
    renderSettings.enableCharacterAnim = Globals::enableCharacterAnim;

    auto events = pollSceneEvents(registry);
    for (const auto& ev : events)
    {
        if (ev.eventId == "scene_loaded")
        {
            if (isDialogueActive(registry))
            {
                endDialogue(registry);
            }
            if (isBattleActive(registry))
            {
                endBattle(registry);
            }
            if (isPauseMenuActive(registry))
            {
                closePauseMenu(registry);
            }

            if (ev.target == "scenes/main_menu.bin")
            {
                bindMainMenuUI(registry, ctx);
            }
            else if (ev.target == "scenes/sign_contract.bin")
            {
                bindSignContractUI(registry, ctx);
            }
            else
            {
                bindMenuHudUI(registry, ctx);
            }
        }
        else if (ev.eventId == "open_pause")
        {
            openPauseMenu(registry);
        }
        else if (ev.eventId == "dialogue")
        {
            startDialogue(registry, aegis::io::getBasePath() + ev.target);
        }
        else if (ev.eventId == "battle")
        {
            static constexpr etl::array<const char*, 2> DEMO_PARTY = {"junpei", "yukari"};
            static constexpr etl::array<const char*, 2> DEMO_ENEMIES = {"cowardly_maya", "merciless_maya"};
            startBattle(registry, "player", DEMO_PARTY, DEMO_ENEMIES);
        }
    }

    renderOverworldDebugPrint(registry);
}

} // namespace p3d
