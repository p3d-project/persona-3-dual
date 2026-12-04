#include "StationView.hpp"
#include "core/globals.hpp"
#include "data/audioDb.hpp"
#include "events/UIEvents.hpp"

StationView::StationView()
{
}

void StationView::setupMusic()
{
    musicCmpt->registerMusic(registry,
                             getAudioFilepath(AudioType::LOCATION, static_cast<int>(LocationAudio::PAULOWNIA_MALL)),
                             getLoopStart(AudioType::LOCATION, static_cast<int>(LocationAudio::PAULOWNIA_MALL)),
                             getLoopEnd(AudioType::LOCATION, static_cast<int>(LocationAudio::PAULOWNIA_MALL)));
}

void StationView::setupCamera()
{
    camConfig.mode = CameraMode::Follow;
    camConfig.initialAngle = ae::q20_12_t{1.5708f} * ae::q20_12_t{2};
    camConfig.distance = ae::q20_12_t{1.0};
    camConfig.height = height + ae::q20_12_t{0.6};
    camConfig.lookAhead = ae::q20_12_t{0.2};
    camConfig.angleIncrement = ae::q20_12_t{0.05};
    camConfig.isRotationLocked = true;
}

void StationView::setupMovement()
{
    movement->configureMovement(MovementConfig(STATION_MAP_WIDTH,
                                               STATION_MAP_HEIGHT,
                                               &station_map[0][0],
                                               tileSize,
                                               ae::q20_12_t::from_raw_value(envConfig->world_offset_x()),
                                               ae::q20_12_t::from_raw_value(envConfig->world_offset_z()),
                                               characterSize,
                                               speed,
                                               height,
                                               characterTranslate,
                                               characterFacingAngle));
}

ViewState StationView::onTileCheck(TileType tile, u32 pressed)
{
    switch (tile)
    {
    case TileType::SCENE_0:
    {
        return ViewState::PAULOWNIA_MALL;
    }
    default:
    {
        break;
    }
    }

    return ViewState::KEEP_CURRENT;
}

void StationView::setupText()
{
    text->configureText(TextConfig(textVideoBuffer, &fontName, fontSize));
    textSub->configureText(TextConfig(textVideoBufferSub, &fontName, fontSize));
}

void StationView::setupUI()
{
    textSub->configureText(TextConfig(textVideoBufferSub, &fontName, fontSize));

    setupPauseMenu();
    setupMenuHUD("Station");

    std::array<UIScreen*, 5> screens = {menuHUDScreen, pauseMenuScreen};
    std::array<UIMenu*, 10> menus = {pauseMenuCmpt};

    getUISystem().on_receive(Event::ConfigureUIScreen{bgSub, bgMain, &oamSub, &oamMain, screens});
    getUISystem().on_receive(Event::ConfigureUIMenu{textSub, menus});
}
