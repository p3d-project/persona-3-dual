#include "data/AssetDb.hpp"
#include "data/BattleDb.hpp"
#include "data/audioDb.hpp"
#include "data/spriteDb.hpp"
#include "dialogueTypes_generated.h"
#include "mapTypes_generated.h"
#include "modelMeta_generated.h"
#include "p3dScene_generated.h"
#include "ui/ui.hpp"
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

    const auto* dorm = p3d::db::getEnvironmentConfig(reg, "iwatodai_dorm_floor_1");
    ASSERT_NE(dorm, nullptr);
    EXPECT_STREQ(dorm->binary_file()->c_str(), "iwatodai_dorm_floor_1.bin");
    ASSERT_EQ(dorm->textures()->size(), 32u);
    ASSERT_EQ(dorm->billboards()->size(), 1u);
    EXPECT_EQ(dorm->billboards()->Get(0)->tex_slot(), 31);

    const auto* mall = p3d::db::getEnvironmentConfig(reg, "paulownia_mall");
    ASSERT_NE(mall, nullptr);
    ASSERT_EQ(mall->textures()->size(), 31u);
    EXPECT_EQ(p3d::db::getEnvironmentConfig(reg, "nonexistent"), nullptr);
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
    EXPECT_NE(findUIWidget(reg, "dialogue", "dialogue_body"), nullptr);
    EXPECT_NE(findUIWidget(reg, "pause_menu", "pause_list"), nullptr);
    EXPECT_NE(findUIWidget(reg, "sign_contract", "contract_keyboard"), nullptr);
    EXPECT_NE(findUIWidget(reg, "main_menu", "main_menu_list"), nullptr);
    EXPECT_NE(findUIWidget(reg, "battle_menu", "battle_list"), nullptr);
}

TEST(DataDbTest, AllElevenDataDrivenScenesLoadAndVerify)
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

    for (const char* name : scenes)
    {
        std::vector<std::uint8_t> buf;
        const std::string path = std::string(P3D_DATA_DIR) + "/scenes/" + name + ".bin";
        const auto* scene =
            aegis::io::loadFlatBuffer<P3D::Scene::P3DSceneDef>(path, P3D::Scene::VerifyP3DSceneDefBuffer, buf);
        ASSERT_NE(scene, nullptr) << "Failed to load scene: " << path;
        EXPECT_STREQ(scene->id()->c_str(), name);
    }

    // Spot-check iwatodai_dorm triggers & stairs
    std::vector<std::uint8_t> dormBuf;
    const auto* dorm = aegis::io::loadFlatBuffer<P3D::Scene::P3DSceneDef>(
        std::string(P3D_DATA_DIR) + "/scenes/iwatodai_dorm.bin", P3D::Scene::VerifyP3DSceneDefBuffer, dormBuf);
    ASSERT_NE(dorm, nullptr);
    EXPECT_EQ(dorm->kind(), P3D::Scene::SceneKind_Overworld);
    ASSERT_NE(dorm->overworld(), nullptr);
    EXPECT_STREQ(dorm->overworld()->environment_name()->c_str(), "iwatodai_dorm_floor_1");
    ASSERT_EQ(dorm->overworld()->stairs()->size(), 3u);
    ASSERT_EQ(dorm->overworld()->landings()->size(), 1u);
    ASSERT_EQ(dorm->overworld()->triggers()->size(), 3u);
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
