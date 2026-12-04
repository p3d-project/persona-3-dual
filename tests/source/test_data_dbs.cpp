#include "data/AssetDb.hpp"
#include "data/audioDb.hpp"
#include "data/spriteDb.hpp"
#include "dialogueTypes_generated.h"
#include "modelMeta_generated.h"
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
