#include "systems/GameFlowSystem.hpp"
#include "core/globals.hpp"
#include "scene.hpp"
#include "systems/AudioSystem.hpp"
#include "systems/BattleSystem.hpp"
#include "systems/DialogueSystem.hpp"
#include "systems/PauseMenuSystem.hpp"
#include "systems/SaveSystem.hpp"
#include "systems/systems.hpp"
#include "ui/ui.hpp"

#include <cstdio>
#include <cstring>
#include <string>

namespace p3d
{
namespace
{
struct GameFlowContext
{
    entt::registry* reg = nullptr;
    int mainMenuDepth = 0;
    std::string versionString;

    void setMainMenuItems(int depth)
    {
        mainMenuDepth = depth;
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

    void onMainMenuMove(int)
    {
        aegis::audio::playSFX(static_cast<SFXId>(SFX::SFX_1), 255, 128);
    }

    void onMainMenuSelect(int selected)
    {
        aegis::audio::playSFX(static_cast<SFXId>(SFX::SFX_2), 255, 128);
        if (mainMenuDepth == 0)
        {
            if (selected == 0)
            {
                setMainMenuItems(1);
            }
            else if (selected == 2)
            {
                aegis::audio::pauseAudio();
                requestSceneTransition(*reg, "scenes/intro.bin", 2458);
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
            if (selected >= 0 && selected < 6)
            {
                aegis::audio::pauseAudio();
                requestSceneTransition(*reg, kLevelScenes[selected], 2458);
            }
        }
    }

    void onMainMenuCancel()
    {
        aegis::audio::playSFX(static_cast<SFXId>(SFX::SFX_0), 255, 128);
        if (mainMenuDepth > 0)
        {
            setMainMenuItems(0);
        }
        else
        {
            aegis::audio::pauseAudio();
            requestSceneTransition(*reg, "scenes/intro.bin", 2458);
        }
    }

    void onContractSubmit(etl::string_view typedName)
    {
        if (!typedName.empty())
        {
            std::memset(saveData.firstName, ' ', sizeof(saveData.firstName));
            const std::size_t copyLen =
                typedName.size() < sizeof(saveData.firstName) ? typedName.size() : sizeof(saveData.firstName);
            std::memcpy(saveData.firstName, typedName.data(), copyLen);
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
    char buf[16];
    std::snprintf(buf,
                  sizeof(buf),
                  "v%u.%u.%u",
                  static_cast<unsigned>(gameVersion.majorVersion),
                  static_cast<unsigned>(gameVersion.minorVersion),
                  static_cast<unsigned>(gameVersion.patchVersion));
    ctx.versionString = buf;

    if (auto* verW = findUIWidget(registry, "main_menu", "version_label"))
    {
        if (auto* lbl = etl::get_if<UILabel>(&verW->data()))
        {
            lbl->text = etl::string_view(ctx.versionString.data(), ctx.versionString.size());
            lbl->dirty = true;
        }
    }

    ctx.setMainMenuItems(0);
    if (auto* listW = findUIWidget(registry, "main_menu", "main_menu_list"))
    {
        if (auto* list = etl::get_if<UIList>(&listW->data()))
        {
            list->onMove = etl::delegate<void(int)>::create<GameFlowContext, &GameFlowContext::onMainMenuMove>(ctx);
            list->onSelect = etl::delegate<void(int)>::create<GameFlowContext, &GameFlowContext::onMainMenuSelect>(ctx);
            list->onCancel = etl::delegate<void()>::create<GameFlowContext, &GameFlowContext::onMainMenuCancel>(ctx);
        }
    }
}

void bindSignContractUI(entt::registry& registry, GameFlowContext& ctx)
{
    if (auto* kbW = findUIWidget(registry, "sign_contract", "contract_keyboard"))
    {
        if (auto* kb = etl::get_if<UIKeyboard>(&kbW->data()))
        {
            kb->onSubmit =
                etl::delegate<void(etl::string_view)>::create<GameFlowContext, &GameFlowContext::onContractSubmit>(ctx);
        }
    }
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
                endDialogue(registry);
            if (isBattleActive(registry))
                endBattle(registry);
            if (isPauseMenuActive(registry))
                closePauseMenu(registry);

            if (ev.target == "scenes/main_menu.bin")
            {
                bindMainMenuUI(registry, ctx);
            }
            else if (ev.target == "scenes/sign_contract.bin")
            {
                bindSignContractUI(registry, ctx);
            }
        }
        else if (ev.eventId == "sign_contract_confirm")
        {
            aegis::save::writeSave(&saveData);
        }
        else if (ev.eventId == "open_pause")
        {
            openPauseMenu(registry);
        }
        else if (ev.eventId == "dialogue")
        {
            startDialogue(registry, fatBasePath + ev.target);
        }
        else if (ev.eventId == "battle")
        {
            startBattle(registry, "player", {"junpei", "yukari"}, {"cowardly_maya", "merciless_maya"});
        }
    }
}

} // namespace p3d
