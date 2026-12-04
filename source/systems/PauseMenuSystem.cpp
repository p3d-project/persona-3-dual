#include "systems/PauseMenuSystem.hpp"
#include "core/globals.hpp"
#include "core/logger.hpp"
#include "systems/SaveSystem.hpp"
#include "ui/ui.hpp"

#include <nds.h>

namespace p3d
{

void openPauseMenu(entt::registry& registry)
{
    auto& ctx = registry.ctx().contains<PauseMenuContext>() ? registry.ctx().get<PauseMenuContext>()
                                                            : registry.ctx().emplace<PauseMenuContext>();
    ctx.active = true;
    Globals::isPauseMenuActive = true;
    hideUIScreen(registry, "menu_hud");
    showUIScreen(registry, "pause_menu");

    if (auto* listW = findUIWidget(registry, "pause_menu", "pause_list"))
    {
        if (auto* list = etl::get_if<UIList>(&listW->data()))
        {
            list->selectedIndex = 0;
            list->scrollOffset = 0;
            list->active = true;
            list->dirty = true;
        }
    }
}

void closePauseMenu(entt::registry& registry)
{
    if (auto* ctx = registry.ctx().find<PauseMenuContext>())
    {
        ctx->active = false;
    }
    Globals::isPauseMenuActive = false;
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

    if ((systemKeysDown & KEY_B) != 0 || (systemKeysDown & KEY_X) != 0)
    {
        closePauseMenu(registry);
        return;
    }

    if ((systemKeysDown & KEY_A) == 0)
    {
        return;
    }

    int selected = -1;
    if (auto* listW = findUIWidget(registry, "pause_menu", "pause_list"))
    {
        if (auto* list = etl::get_if<UIList>(&listW->data()))
        {
            selected = list->selectedIndex;
        }
    }

    switch (selected)
    {
    case 5: // Save
        aegis::save::writeSave(&saveData);
        ctx->infoMessage = "Game saved!";
        break;
    case 7: // Close
        closePauseMenu(registry);
        return;
    default:
        ctx->infoMessage = "Not implemented yet";
        break;
    }

    if (auto* infoW = findUIWidget(registry, "pause_menu", "pause_info"))
    {
        if (auto* tb = etl::get_if<UITextBox>(&infoW->data()))
        {
            tb->text = etl::string_view(ctx->infoMessage.data(), ctx->infoMessage.size());
            tb->dirty = true;
        }
    }
}

} // namespace p3d
