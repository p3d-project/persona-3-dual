#include "Scene.hpp"
#include "data/AssetDb.hpp"
#include "data/AudioDb.hpp"
#include "data/BattleDb.hpp"
#include "data/SpriteDb.hpp"
#include "dialogueTypes_generated.h"
#include "environmentTypes_generated.h"
#include "mapTypes_generated.h"
#include "modelMeta_generated.h"
#include "scenes_generated.h"
#include "ui/UI.hpp"
#include "utils/FlatBufferLoader.hpp"

#include <entt/entt.hpp>
#include <gtest/gtest.h>
#include <string>

TEST(DataDbTest, AssetsDbLoadsAndResolvesKeys)
{
    entt::registry reg;
    const std::string path = std::string(P3D_DATA_DIR) + "/db/assets_db.bin";
    ASSERT_TRUE(p3d::db::loadAssetsDb(reg, path));

    const auto* db = p3d::db::getAssetsDb(reg);
    ASSERT_NE(db, nullptr);
    ASSERT_NE(db->audio(), nullptr);
    ASSERT_EQ(db->audio()->size(), 13u);

    const auto* tightrope = db->audio()->LookupByKey(
        p3d::db::makeAssetKey(static_cast<int>(AudioType::MENU), static_cast<int>(MenuAudio::TIGHTROPE)));
    ASSERT_NE(tightrope, nullptr);
    EXPECT_STREQ(tightrope->filename()->c_str(), "menus/title/tightrope");
    EXPECT_EQ(tightrope->loop_start_raw(), 73572);
    EXPECT_EQ(tightrope->loop_end_raw(), 270672);

    ASSERT_NE(db->sprites(), nullptr);
    ASSERT_EQ(db->sprites()->size(), 48u);
    const auto* corner = db->sprites()->LookupByKey(
        p3d::db::makeAssetKey(static_cast<int>(SpriteType::DIALOGUE), static_cast<int>(DialogueSprite::CORNER)));
    ASSERT_NE(corner, nullptr);
    EXPECT_STREQ(corner->filename()->c_str(), "corner");
}

TEST(DataDbTest, AllFourEnvironmentMetaBinsLoadFromFlatBuffers)
{
    const char* envs[] = {"iwatodai_dorm_floor_1", "iwatodai_streets", "paulownia_mall", "station"};
    for (const char* name : envs)
    {
        std::vector<std::uint8_t> buf;
        const std::string path = std::string(P3D_DATA_DIR) + "/environments/" + name + "/" + name + ".meta.bin";
        const auto* cfg =
            aegis::io::loadFlatBuffer<Types::EnvironmentConfig>(path, Types::VerifyEnvironmentConfigBuffer, buf);
        ASSERT_NE(cfg, nullptr) << "Failed to load environment meta: " << path;
        EXPECT_STREQ(cfg->name()->c_str(), name);
        ASSERT_NE(cfg->textures(), nullptr);
        EXPECT_GT(cfg->textures()->size(), 0u);
    }

    std::vector<std::uint8_t> dormBuf;
    const auto* dorm = aegis::io::loadFlatBuffer<Types::EnvironmentConfig>(
        std::string(P3D_DATA_DIR) + "/environments/iwatodai_dorm_floor_1/iwatodai_dorm_floor_1.meta.bin",
        Types::VerifyEnvironmentConfigBuffer,
        dormBuf);
    ASSERT_NE(dorm, nullptr);
    EXPECT_STREQ(dorm->binary_file()->c_str(), "iwatodai_dorm_floor_1.bin");
    ASSERT_EQ(dorm->textures()->size(), 32u);
    ASSERT_EQ(dorm->billboards()->size(), 1u);
    EXPECT_EQ(dorm->billboards()->Get(0)->tex_slot(), 31);
}

TEST(DataDbTest, MakotoModelMetaLoadsAndResolvesClips)
{
    std::vector<std::uint8_t> buf;
    const std::string path = std::string(P3D_DATA_DIR) + "/models/makoto/makoto.meta.bin";
    const auto* meta = aegis::io::loadFlatBuffer<Types::ModelMeta>(path, Types::VerifyModelMetaBuffer, buf);
    ASSERT_NE(meta, nullptr);
    EXPECT_STREQ(meta->name()->c_str(), "makoto");
    ASSERT_EQ(meta->textures()->size(), 5u);
    EXPECT_EQ(meta->textures()->Get(1)->width(), 64);
    EXPECT_EQ(meta->textures()->Get(1)->height(), 32);
    EXPECT_FALSE(meta->textures()->Get(1)->is_rgba());

    ASSERT_EQ(meta->clips()->size(), 24u);
    const auto* walk = meta->clips()->LookupByKey("PLAYER_ROOT_MODEL_MOTION_0002");
    ASSERT_NE(walk, nullptr);
    EXPECT_EQ(walk->index(), 3);
    const auto* idle = meta->clips()->LookupByKey("PLAYER_ROOT_MODEL_MOTION");
    ASSERT_NE(idle, nullptr);
    EXPECT_EQ(idle->index(), 0);
}

TEST(DataDbTest, DemoDialogueGraphLoadsWithControlCodesAndBranches)
{
    std::vector<std::uint8_t> buf;
    const std::string path = std::string(P3D_DATA_DIR) + "/dialogue/demo_dialogue.bin";
    const auto* graph = aegis::io::loadFlatBuffer<Types::DialogueGraph>(path, Types::VerifyDialogueGraphBuffer, buf);
    ASSERT_NE(graph, nullptr);
    EXPECT_EQ(graph->start_node(), 0);
    ASSERT_EQ(graph->busts()->size(), 3u);
    ASSERT_EQ(graph->nodes()->size(), 29u);

    const auto* node0 = graph->nodes()->LookupByKey(0);
    ASSERT_NE(node0, nullptr);
    EXPECT_STREQ(node0->speaker()->c_str(), "Aigis");
    EXPECT_EQ(node0->text()->str(),
              "Yukari, the{color:7} east path{color:reset} is closed after sundown. "
              "It's the second time I have stated this.");

    const auto* node6 = graph->nodes()->LookupByKey(6);
    ASSERT_NE(node6, nullptr);
    ASSERT_EQ(node6->choices()->size(), 3u);
    EXPECT_EQ(node6->choices()->Get(0)->next_node(), 7);
    EXPECT_EQ(node6->choices()->Get(1)->next_node(), 12);
    EXPECT_EQ(node6->choices()->Get(2)->next_node(), 15);
}

TEST(DataDbTest, BattleDbLoadsAndResolvesAllTables)
{
    entt::registry reg;
    const std::string path = std::string(P3D_DATA_DIR) + "/db/battle_db.bin";
    ASSERT_TRUE(p3d::db::loadBattleDb(reg, path));

    const auto* db = p3d::db::getBattleDb(reg);
    ASSERT_NE(db, nullptr);
    ASSERT_EQ(db->armours()->size(), 3u);
    ASSERT_EQ(db->weapons()->size(), 3u);
    ASSERT_EQ(db->shoes()->size(), 2u);
    ASSERT_EQ(db->skills()->size(), 11u);
    ASSERT_EQ(db->personas()->size(), 4u);
    ASSERT_EQ(db->enemies()->size(), 2u);
    ASSERT_EQ(db->characters()->size(), 3u);

    const auto* agi = db->skills()->LookupByKey("agi");
    ASSERT_NE(agi, nullptr);
    EXPECT_STREQ(agi->name()->c_str(), "Agi");
    EXPECT_EQ(agi->cost(), 3);
    EXPECT_EQ(agi->move_power(), 40u);
    EXPECT_EQ(agi->element(), P3D::Battle::Element_Fire);

    const auto* orpheus = db->personas()->LookupByKey("orpheus");
    ASSERT_NE(orpheus, nullptr);
    EXPECT_STREQ(orpheus->name()->c_str(), "Orpheus");
    ASSERT_EQ(orpheus->skill_ids()->size(), 2u);
    EXPECT_STREQ(orpheus->skill_ids()->Get(0)->c_str(), "agi");
    EXPECT_EQ(orpheus->stats()->affinities()->Get(static_cast<int>(P3D::Battle::Element_Electricity)),
              P3D::Battle::Affinity_Weak);

    const auto* player = db->characters()->LookupByKey("player");
    ASSERT_NE(player, nullptr);
    EXPECT_EQ(player->max_hp(), 72u);
    EXPECT_STREQ(player->weapon_id()->c_str(), "short_sword");
    ASSERT_EQ(player->persona_ids()->size(), 2u);

    const auto* maya = db->enemies()->LookupByKey("merciless_maya");
    ASSERT_NE(maya, nullptr);
    EXPECT_EQ(maya->max_hp(), 83u);
    EXPECT_EQ(maya->stats()->affinities()->Get(static_cast<int>(P3D::Battle::Element_Electricity)),
              P3D::Battle::Affinity_Null);
}

TEST(DataDbTest, AllDataDrivenUIScreensLoadIntoUIContext)
{
    entt::registry reg;
    const char* screens[] = {"menu_hud", "dialogue", "pause_menu", "sign_contract", "main_menu", "battle_menu"};
    for (const char* name : screens)
    {
        const std::string path = std::string(P3D_DATA_DIR) + "/ui/" + name + ".bin";
        ASSERT_TRUE(loadUIScreen(reg, name, path)) << "Failed to load UI screen: " << path;
    }

    EXPECT_NE(findUIWidget(reg, "menu_hud", "hud_location"), nullptr);
    EXPECT_NE(findUIWidget(reg, "menu_hud", "hud_pause_touch"), nullptr);
    EXPECT_NE(findUIWidget(reg, "dialogue", "dialogue_speaker"), nullptr);
    EXPECT_NE(findUIWidget(reg, "dialogue", "dialogue_body"), nullptr);
    EXPECT_NE(findUIWidget(reg, "dialogue", "dialogue_bust"), nullptr);
    EXPECT_NE(findUIWidget(reg, "pause_menu", "pause_list"), nullptr);
    EXPECT_NE(findUIWidget(reg, "pause_menu", "pause_sel_0"), nullptr);
    EXPECT_NE(findUIWidget(reg, "sign_contract", "contract_name_entry"), nullptr);
    EXPECT_NE(findUIWidget(reg, "main_menu", "main_menu_list"), nullptr);
    EXPECT_NE(findUIWidget(reg, "battle_menu", "battle_list"), nullptr);
}

TEST(DataDbTest, AllElevenNativeAegisScenesLoadIntoECS)
{
    const char* scenes[] = {"disclaimer",
                            "intro_video",
                            "intro",
                            "main_menu",
                            "cutscene_1",
                            "sign_contract",
                            "cutscene_2",
                            "iwatodai_dorm",
                            "iwatodai_streets",
                            "paulownia_mall",
                            "station"};

    entt::registry reg;
    for (const char* name : scenes)
    {
        const std::string path = std::string(P3D_DATA_DIR) + "/scenes/" + name + ".bin";
        ASSERT_TRUE(loadScene(reg, etl::string_view(path.data(), path.size()))) << "Failed to load scene: " << path;
        const auto* scene = getActiveSceneDef(reg);
        ASSERT_NE(scene, nullptr);
        ASSERT_NE(scene->scene_data(), nullptr);
        EXPECT_STREQ(scene->scene_data()->name()->c_str(), name);
    }

    // Spot-check Intro 2D choreography, sprites, and input transitions via Aegis Engine SceneDef
    const std::string introPath = std::string(P3D_DATA_DIR) + "/scenes/intro.bin";
    ASSERT_TRUE(loadScene(reg, etl::string_view(introPath.data(), introPath.size())));
    const auto* intro = getActiveSceneDef(reg);
    ASSERT_NE(intro, nullptr);
    ASSERT_NE(intro->graphics_data(), nullptr);
    EXPECT_EQ(intro->graphics_data()->video_set_mode(), Nds::VideoMode_MODE_3_2D);
    ASSERT_EQ(intro->graphics_data()->bg_init()->size(), 4u);
    ASSERT_EQ(intro->graphics_data()->bg_init_sub()->size(), 3u);
    ASSERT_EQ(intro->timeline()->size(), 5u);
    ASSERT_EQ(intro->effects()->size(), 2u);
    ASSERT_EQ(intro->input_transitions()->size(), 2u);

    // Spot-check Iwatodai Dorm 3D entities, stairs, landings, and tile triggers via Aegis Engine SceneDef
    const std::string dormPath = std::string(P3D_DATA_DIR) + "/scenes/iwatodai_dorm.bin";
    ASSERT_TRUE(loadScene(reg, etl::string_view(dormPath.data(), dormPath.size())));
    const auto* dorm = getActiveSceneDef(reg);
    ASSERT_NE(dorm, nullptr);
    ASSERT_TRUE(reg.ctx().contains<const Types::View3DConfig*>());
    ASSERT_TRUE(reg.ctx().contains<const Types::CameraConfig*>());
    EXPECT_STREQ(dorm->environment_path()->c_str(),
                 "environments/iwatodai_dorm_floor_1/iwatodai_dorm_floor_1.meta.bin");
    ASSERT_EQ(dorm->tile_triggers()->size(), 3u);

    int moveEntities = 0;
    for (auto [entity, moveCfg, animCfg] :
         reg.view<const Types::MovementConfig*, const Types::AnimationConfig*>().each())
    {
        (void)entity;
        ++moveEntities;
        EXPECT_STREQ(moveCfg->collision_map_path()->c_str(), "maps/iwatodai_dorm_floor_1.bin");
        ASSERT_EQ(moveCfg->stairs()->size(), 3u);
        ASSERT_EQ(moveCfg->landings()->size(), 1u);
        EXPECT_STREQ(animCfg->meta_file_path()->c_str(), "models/makoto/makoto.meta.bin");
    }
    EXPECT_EQ(moveEntities, 1);

    unloadScene(reg);
}

TEST(DataDbTest, AllFourCollisionMapsLoadZeroCopyFromFlatBuffers)
{
    struct ExpectedMap
    {
        const char* name;
        std::uint16_t width;
        std::uint16_t height;
    };
    const ExpectedMap expected[] = {
        {"iwatodai_dorm_floor_1", 72, 112},
        {"iwatodai_streets", 160, 90},
        {"paulownia_mall", 192, 139},
        {"station", 41, 96},
    };

    for (const auto& m : expected)
    {
        std::vector<std::uint8_t> buf;
        const std::string path = std::string(P3D_DATA_DIR) + "/maps/" + m.name + ".bin";
        const auto* cmap = aegis::io::loadFlatBuffer<Types::CollisionMap>(path, Types::VerifyCollisionMapBuffer, buf);
        ASSERT_NE(cmap, nullptr) << "Failed to load collision map: " << path;
        EXPECT_STREQ(cmap->name()->c_str(), m.name);
        EXPECT_EQ(cmap->width(), m.width);
        EXPECT_EQ(cmap->height(), m.height);
        ASSERT_NE(cmap->tiles(), nullptr);
        EXPECT_EQ(cmap->tiles()->size(), static_cast<flatbuffers::uoffset_t>(m.width * m.height));
    }
}
