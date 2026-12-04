#include "IwatodaiStreetsView.hpp"
#include "core/globals.hpp"
#include "data/BattleDb.hpp"
#include "data/audioDb.hpp"
#include "events/BattleEvents.hpp"
#include "events/UIEvents.hpp"
#include "systems/BattleSystem.hpp"
#include "types/P3DTileTypes.hpp"

IwatodaiStreetsView::IwatodaiStreetsView()
{
    // Battle setup (loaded from FlatBuffers battle_db.bin)
    if (const auto* junpei = p3d::db::getCharacterProfile(registry, "junpei"))
    {
        characterProfiles.push_back(*junpei);
    }
    if (const auto* yukari = p3d::db::getCharacterProfile(registry, "yukari"))
    {
        characterProfiles.push_back(*yukari);
    }

    if (const auto* cowardly = p3d::db::getEnemyProfile(registry, "cowardly_maya"))
    {
        enemyProfiles.push_back(*cowardly);
    }
    if (const auto* merciless = p3d::db::getEnemyProfile(registry, "merciless_maya"))
    {
        enemyProfiles.push_back(*merciless);
    }
}

IwatodaiStreetsView::~IwatodaiStreetsView()
{
    enemyProfiles.clear();
    characterProfiles.clear();
}

void IwatodaiStreetsView::startBattle()
{
    // start battle
    const auto* playerProfile = p3d::db::getCharacterProfile(registry, "player");
    if (!playerProfile)
    {
        return;
    }
    CharacterProfile playerCopy = *playerProfile;
    musicCmpt->stopMusic(registry);
    getBattleSystem().setMusicComponent(musicCmpt);
    Event::ExecuteBattle msg(playerCopy, characterProfiles, enemyProfiles, battleStartCondition);
    getBattleSystem().on_receive(msg);
}

void IwatodaiStreetsView::setupCamera()
{
    camConfig.mode = CameraMode::Follow;
    camConfig.initialAngle = ae::q20_12_t{1.5708 * 2};
    camConfig.distance = ae::q20_12_t{1};
    camConfig.height = height + ae::q20_12_t{0.6};
    camConfig.lookAhead = ae::q20_12_t{0.2};
    camConfig.angleIncrement = ae::q20_12_t{0.05};
    camConfig.isRotationLocked = true;
}

void IwatodaiStreetsView::setupMovement()
{
    movement->configureMovement(MovementConfig(IWATODAI_STREETS_MAP_WIDTH,
                                               IWATODAI_STREETS_MAP_HEIGHT,
                                               &iwatodai_streets_map[0][0],
                                               tileSize,
                                               ae::q20_12_t::from_raw_value(envConfig->world_offset_x()),
                                               ae::q20_12_t::from_raw_value(envConfig->world_offset_z()),
                                               characterSize,
                                               speed,
                                               height,
                                               characterTranslate,
                                               characterFacingAngle));
}

void IwatodaiStreetsView::setupMusic()
{
    musicCmpt->registerMusic(registry,
                             getAudioFilepath(AudioType::LOCATION, static_cast<int>(LocationAudio::SUMMER_BOUND)),
                             getLoopStart(AudioType::LOCATION, static_cast<int>(LocationAudio::SUMMER_BOUND)),
                             getLoopEnd(AudioType::LOCATION, static_cast<int>(LocationAudio::SUMMER_BOUND)));
}

ViewState IwatodaiStreetsView::onTileCheck(TileType tile, u32 pressed)
{
    if (tile == P3DTile::SHD_W)
    {
        if (!promptDrawn)
        {
            menuHUDScreen->setTextContent("\xFF\x02\x01 Battle Zone", TextColor::DualGreen);
            promptDrawn = true;
        }
        if (pressed & KEY_A)
        {
            phase = ViewPhase::BATTLE;
            prevEnvironmentState = false;
        }

        return ViewState::KEEP_CURRENT;
    }

    switch (tile)
    {
    case TileType::SCENE_0:
    {
        musicCmpt->pauseMusic();
        return ViewState::IWATODAI_DORM;
    }

    case TileType::SCENE_1:
    {
        musicCmpt->pauseMusic();
        return ViewState::PAULOWNIA_MALL;
    }

    case TileType::SCENE_2:
    {
        musicCmpt->pauseMusic();
        return ViewState::STATION;
    }

    default:
    {
        if (promptDrawn)
        {
            menuHUDScreen->setTextContent("Streets", TextColor::White);
            promptDrawn = false;
        }
        break;
    }
    }

    return ViewState::KEEP_CURRENT;
}

void IwatodaiStreetsView::setupText()
{
    text->configureText(TextConfig(textVideoBuffer, &fontName, fontSize));
    textSub->configureText(TextConfig(textVideoBufferSub, &fontName, fontSize));
}

void IwatodaiStreetsView::setupUI()
{
    textSub->configureText(TextConfig(textVideoBufferSub, &fontName, fontSize));

    battleMenuCmpt = BattleMenu::getInstance();
    setupPauseMenu();
    setupMenuHUD("Streets");

    std::array<UIScreen*, 5> screens = {menuHUDScreen, pauseMenuScreen};
    std::array<UIMenu*, 10> menus = {pauseMenuCmpt, battleMenuCmpt};

    getUISystem().on_receive(Event::ConfigureUIScreen{bgSub, bgMain, &oamSub, &oamMain, screens});
    getUISystem().on_receive(Event::ConfigureUIMenu{textSub, menus});
}
