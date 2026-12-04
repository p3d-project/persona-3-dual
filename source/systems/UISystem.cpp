#include "UISystem.hpp"
#include "components/menus/BattleMenu.hpp"
#include "components/menus/MainMenu.hpp"
#include "components/menus/PauseMenu.hpp"
#include "components/screens/DialogueScreen.hpp"
#include "components/screens/MenuHUDScreen.hpp"
#include "core/globals.hpp"
#include "core/logger.hpp"
#include "types/P3DAudioTypes.hpp"
#include "types/ndsTypes.hpp"
#include "types/types.hpp"

void UISystem::init()
{
    active = false;
    renderUIText = false;
}

void UISystem::update(ae::q20_12_t dt)
{
    // apply screen switches at the start of the frame, while still in VBlank
    if (pendingScreen != nullptr)
    {
        applyPendingScreen();
    }

    // skip if nullptr or not active
    if ((activeMenu == nullptr) || !activeMenu->isActive)
    {
        return;
    }

    // handle active alert: draw message, allow skipping, and block menu input until dismissed or expired
    if (activeMenu->isAlertActive())
    {
        if (!activeMenu->alertMessagePrinted)
        {
            text->clearScreen();
            text->drawText(activeMenu->alertText, 0, 0, TextColor::White);
            activeMenu->alertMessagePrinted = true;
        }
        else if (systemKeysDown & (KEY_A | KEY_B))
        {
            cancelSFX();
            if (sfxCmpt != nullptr)
            {
                sfxCmpt->playSFX(static_cast<SFXId>((systemKeysDown & KEY_A) ? SFX::SFX_2 : SFX::SFX_0), 255, 128);
            }
            activeMenu->clearAlert();
            renderUIText = true;
            return;
        }
        return;
    }
    else if (activeMenu->alertMessagePrinted)
    {
        // alert just expired, clear alert area and re-render menu
        activeMenu->clearAlert();
        renderUIText = true;
    }

    bool selectionWasMoving = activeMenu->selectionOffset() != 0;
    activeMenu->updateAnimation();
    if (selectionWasMoving || activeMenu->selectionOffset() != 0)
    {
        renderUIText = true;
    }

    // run the hook
    ViewState updateHookState = activeMenu->updateHook();
    if (updateHookState != ViewState::DEFAULT)
    {
        on_receive(Event::SwitchView{updateHookState});
        return;
    }

    // navigate options
    if (systemKeysDown & KEY_DOWN)
    {
        if (sfxCmpt != nullptr)
        {
            sfxCmpt->playSFX(static_cast<SFXId>(SFX::SFX_1), 255, 128);
        }
        activeMenu->selectedOption = (activeMenu->selectedOption + 1) % activeMenu->options.size();
        activeMenu->animateSelection();
        renderUIText = true;
    }
    else if (systemKeysDown & KEY_UP)
    {
        if (sfxCmpt != nullptr)
        {
            sfxCmpt->playSFX(static_cast<SFXId>(SFX::SFX_1), 255, 128);
        }
        activeMenu->selectedOption =
            (activeMenu->selectedOption + activeMenu->options.size() - 1) % activeMenu->options.size();
        activeMenu->animateSelection();
        renderUIText = true;
    }

    // Adjust scroll position
    if (activeMenu->selectedOption < activeMenu->startIndex)
    {
        activeMenu->startIndex = activeMenu->selectedOption;
        text->clearScreen();
        renderUIText = true;
    }
    else if (activeMenu->selectedOption >= activeMenu->startIndex + activeMenu->visibleOptions)
    {
        activeMenu->startIndex = activeMenu->selectedOption - activeMenu->visibleOptions + 1;
        text->clearScreen();
        renderUIText = true;
    }

    if (systemKeysDown & KEY_A)
    {
        cancelSFX();
        if (sfxCmpt != nullptr)
        {
            sfxCmpt->playSFX(static_cast<SFXId>(SFX::SFX_2), 255, 128);
        }
        text->clearScreen();
        renderUIText = true;

        if (!activeMenu->options.empty() && activeMenu->selectedOption >= 0 &&
            activeMenu->selectedOption < static_cast<int>(activeMenu->options.size()))
        {
            if (activeMenu->options[activeMenu->selectedOption].onSelect != nullptr)
            {
                ViewState result = (activeMenu->*(activeMenu->options[activeMenu->selectedOption].onSelect))();
                if (result != ViewState::KEEP_CURRENT)
                {
                    activeMenu->nextViewState = result;
                    activeMenu->isActive = false;
                }
            }
        }

        if (activeMenu->isActive && activeMenu->isAlertActive())
        {
            renderUIText = false;
            text->drawText(activeMenu->alertText, 0, 0, TextColor::White);
            activeMenu->alertMessagePrinted = true;
            return;
        }
    }
    else if (systemKeysDown & KEY_B)
    {
        cancelSFX();
        if (sfxCmpt != nullptr)
        {
            sfxCmpt->playSFX(static_cast<SFXId>(SFX::SFX_0), 255, 128);
        }
        activeMenu->selectedOption = 0;
        activeMenu->startIndex = 0;
        text->clearScreen();
        renderUIText = true;
        activeMenu->prevOption();
    }

    // blink the "Pause" text
    if (!activeMenu->customRender && activeMenu->pauseMessage.length() != 0)
    {
        if (frame % 60 < 30)
        {
            text->drawText(activeMenu->pauseMessage, 0, 0, TextColor::White);
        }
        else
        {
            text->clearArea(0, 0, 256, text->getFontSize() + text->getLineSpacing());
        }
    }

    // display options
    int textSize = text->getFontSize();
    if (renderUIText)
    {
        renderUIText = false;
        if (!activeMenu->customRender)
        {
            // Clear only the option list region so selection slide animation does not ghost.
            const int optionsTop = textSize;
            const int optionsHeight = textSize * activeMenu->visibleOptions + text->getLineSpacing();
            text->clearArea(0, optionsTop, 256, optionsHeight);
            for (int i = 0;
                 i < activeMenu->visibleOptions && activeMenu->startIndex + i < int(activeMenu->options.size());
                 i++)
            {
                int option = activeMenu->startIndex + i;
                TextColor color = option == activeMenu->selectedOption ? TextColor::Blue : TextColor::White;
                int x = option == activeMenu->selectedOption ? 10 + activeMenu->selectionOffset() : 10;
                text->drawText(activeMenu->options[option].name, x, textSize + textSize * i, color);
            }
        }
    }

    if (activeMenu->nextViewState != ViewState::KEEP_CURRENT)
    {
        on_receive(Event::SwitchView{activeMenu->nextViewState});
    }
}

void UISystem::shutdown()
{
    resetUIResources();
}

void UISystem::setSFXComponent(SFXComponent* sfx)
{
    sfxCmpt = sfx;
}

void UISystem::on_receive(const Event::SwitchView& msg)
{
    logMessage(LogSeverity::DEBUG, "View switch event received");
    nextView = msg.nextView;
}

void UISystem::on_receive(const Event::ResetUIResources& /*msg*/)
{
    resetUIResources();
}

void UISystem::on_receive(const Event::ConfigureUIScreen& config)
{
    // reset previous config
    cleanupScreens();

    // update() must run to apply pending screens, even in views without menus
    active = true;

    // set background
    oamSub = config.oamSub;
    oamMain = config.oamMain;

    lruBgSub = config.bgSub;
    hwBgSub = config.bgSub;

    lruBgMain = config.bgMain;
    hwBgMain = config.bgMain;

    hideAllScreens();

    // register screens
    for (UIScreen* screen : config.screens)
    {
        if (screen == nullptr)
        {
            continue;
        }

        registerScreen(screen);
    }
}

void UISystem::on_receive(const Event::ConfigureUIMenu& config)
{
    // reset previous config
    cleanupMenus();

    active = true;
    menus = config.menus;
    text = config.text;

    int textSize = text->getFontSize();

    for (UIMenu*& menu : menus)
    {
        // skip if nullptr
        if (menu == nullptr)
        {
            continue;
        }

        menu->isActive = false;
        menu->text = text;
        /// @note 192px is the screen height. 1 row is reserved for the flashing text. Each line takes the font size height
        if (!menu->customRender)
        {
            menu->visibleOptions = (192 / textSize) - 1;
        }
    }
}

void UISystem::on_receive(const Event::ShowScreen& msg)
{
    if (msg.screen == nullptr)
    {
        logMessage(LogSeverity::ERROR, "ShowScreen event received with nullptr screen");
        return;
    }

    pendingScreen = msg.screen;
}

void UISystem::applyPendingScreen()
{
    UIScreen* screen = pendingScreen;
    pendingScreen = nullptr;

    // check if it is already loaded. If not, load it in
    if (!screen->isLoaded)
    {
        // add screen if space
        if (screen->isMain ? (screenMainCount < 2) : (screenSubCount < 3))
        {
            registerScreen(screen);
        }
        // swap out screens if no space
        else
        {
            UIScreen* oldScreen = nullptr;

            // remove the least recently displayed screen
            if (screen->isMain)
            {
                int targetBgId = lruBgMain[0];
                for (int i = 0; i < 2; i++)
                {
                    if ((loadedMain[i] != nullptr) && (loadedMain[i]->bgId == targetBgId))
                    {
                        oldScreen = loadedMain[i];
                        loadedMain[i] = screen;
                        break;
                    }
                }
            }
            else
            {
                int targetBgId = lruBgSub[0];
                for (int i = 0; i < 3; i++)
                {
                    if ((loadedSub[i] != nullptr) && (loadedSub[i]->bgId == targetBgId))
                    {
                        oldScreen = loadedSub[i];
                        loadedSub[i] = screen;
                        break;
                    }
                }
            }

            if (oldScreen != nullptr)
            {
                oldScreen->unload();
                oldScreen->isLoaded = false;

                screen->bgId = oldScreen->bgId;
                screen->oam = oldScreen->oam;
                oldScreen->bgId = -1;
                oldScreen->oam = nullptr;
            }
            else
            {
                logMessage(LogSeverity::ERROR, "Failed to find LRU screen to evict");
            }

            screen->load();
            screen->isLoaded = true;
        }
    }

    // load screen
    hideAllScreens();

    /// display sprites on screen
    screen->renderSprites();

    /// display background on screen
    aegis::render::showBg(screen->bgId);

    /// text goes after the background is shown, so it does not extend the time with no background visible
    screen->renderText();

    // update the "least recently updated" index
    lruUpdate(screen->bgId, screen->isMain);

    logMessage(LogSeverity::DEBUG, "ShowScreen event processed");
}

void UISystem::on_receive(const Event::HideAllScreens& /*msg*/)
{
    hideAllScreens();
}

void UISystem::on_receive(const Event::ShowMenu& msg)
{
    if (msg.menu == nullptr)
    {
        logMessage(LogSeverity::WARNING, "ShowMenu event received with nullptr menu");
        return;
    }

    logMessage(LogSeverity::DEBUG, "ShowMenu event processed");

    if (sfxCmpt != nullptr)
    {
        sfxCmpt->registerSFX(static_cast<SFXId>(SFX::SFX_1));
        sfxCmpt->registerSFX(static_cast<SFXId>(SFX::SFX_2));
        sfxCmpt->registerSFX(static_cast<SFXId>(SFX::SFX_0));
    }

    if (activeMenu != nullptr)
    {
        activeMenu->isActive = false;
    }

    renderUIText = true;
    activeMenu = msg.menu;
    activeMenu->resetMenu();
    activeMenu->isActive = true;
}

void UISystem::on_receive(const Event::HideAllMenus& /*msg*/)
{
    renderUIText = false;
    if (activeMenu != nullptr)
    {
        activeMenu->resetMenu();
        activeMenu = nullptr;
    }
}

void UISystem::on_receive(const Event::RenderUIText& /*msg*/)
{
    renderUIText = true;
}

void UISystem::lruUpdate(int id, bool isMain)
{
    if (isMain)
    {
        int pos = 0;

        // find where the existing id currently is
        for (int i = 0; i < 2; i++)
        {
            if (lruBgMain[i] == id)
            {
                pos = i;
                break;
            }
        }

        // shift everything after that position to the left to close the gap
        for (int i = pos; i < 1; i++)
        {
            lruBgMain[i] = lruBgMain[i + 1];
        }

        // place the updated id at the very end (most recently used)
        lruBgMain[1] = id;
    }
    else
    {
        int pos = 0;

        // find where the existing id currently is
        for (int i = 0; i < 3; i++)
        {
            if (lruBgSub[i] == id)
            {
                pos = i;
                break;
            }
        }

        // shift everything after that position to the left to close the gap
        for (int i = pos; i < 2; i++)
        {
            lruBgSub[i] = lruBgSub[i + 1];
        }

        // place the updated id at the very end (most recently used)
        lruBgSub[2] = id;
    }
}

void UISystem::registerScreen(UIScreen* screen)
{
    if (screen == nullptr)
    {
        logMessage(LogSeverity::ERROR, "Called with nullptr screen");
        return;
    }

    logMessage(LogSeverity::DEBUG, "Screen registered successfully");

    // load screen
    if (screen->isMain && screenMainCount < 2)
    {
        loadedMain[screenMainCount] = screen;
        screen->bgId = hwBgMain[screenMainCount];
        screenMainCount++;
        screen->oam = oamMain;
        screen->load();
        screen->isLoaded = true;
        return;
    }
    else if (!screen->isMain && screenSubCount < 3)
    {
        loadedSub[screenSubCount] = screen;
        screen->bgId = hwBgSub[screenSubCount];

        screenSubCount++;
        screen->oam = oamSub;
        screen->load();
        screen->isLoaded = true;
        return;
    }

    // throw error (too many screens registered)
    if (screen->isMain)
    {
        logMessage(LogSeverity::ERROR,
                   "Too many main screens registered. A maximum of 2 main screens can be registered.");
        return;
    }
    else
    {
        logMessage(LogSeverity::ERROR,
                   "Too many sub screens registered. A maximum of 3 sub screens can be registered.");
        return;
    }
}

void UISystem::hideAllScreens()
{
    // hide sub screens
    for (UIScreen* val : loadedSub)
    {
        if (val == nullptr)
        {
            continue;
        }
        aegis::render::hideBg(val->bgId);
        val->removeSprites();
    }

    // NOTE: do not hide the 3D layer
    // hide main screens
    for (UIScreen* val : loadedMain)
    {
        if (val == nullptr)
        {
            continue;
        }
        aegis::render::hideBg(val->bgId);
        val->removeSprites();
    }
}

void UISystem::cleanupScreens()
{
    // the pending screen may belong to the view being cleaned up
    pendingScreen = nullptr;

    // reset all bg ids, UIScreens
    // sub
    for (int i = 0; i < 3; i++)
    {
        lruBgSub[i] = hwBgSub[i];
        if (loadedSub[i] == nullptr)
        {
            continue;
        }
        loadedSub[i]->unload();
        loadedSub[i]->isLoaded = false;
        loadedSub[i]->oam = nullptr;
        loadedSub[i]->bgId = -1;
        loadedSub[i] = nullptr;
    }

    // main
    for (int j = 0; j < 2; j++)
    {
        lruBgMain[j] = hwBgMain[j];
        if (loadedMain[j] == nullptr)
        {
            continue;
        }
        loadedMain[j]->unload();
        loadedMain[j]->isLoaded = false;
        loadedMain[j]->oam = nullptr;
        loadedMain[j]->bgId = -1;
        loadedMain[j] = nullptr;
    }

    screenMainCount = 0;
    screenSubCount = 0;
}

void UISystem::cancelSFX()
{
    if (sfxCmpt != nullptr)
    {
        sfxCmpt->stopSFX();
    }
}

void UISystem::resetUIResources()
{
    cancelSFX();
    cleanupScreens();
    cleanupMenus();

    active = false;
    renderUIText = false;
    sfxCmpt = nullptr;
}

void UISystem::cleanupMenus()
{
    if (activeMenu != nullptr)
    {
        activeMenu->resetMenu();
        activeMenu = nullptr;
    }

    for (UIMenu* menu : menus)
    {
        if (menu != nullptr)
        {
            menu->text = nullptr;
        }
    }

    menus = {};
    text = nullptr;
}
