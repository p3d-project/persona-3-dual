#include "Scene.hpp"
#include "data/AssetDb.hpp"
#include "data/AudioDb.hpp"
#include "data/BattleDb.hpp"
#include "dialogueTypes_generated.h"
#include "environmentTypes_generated.h"
#include "mapTypes_generated.h"
#include "scenes_generated.h"
#include "types/ModelTypes.hpp"
#include "ui/UI.hpp"
#include "uiTypes_generated.h"
#include "utils/FlatBufferLoader.hpp"
#include "utils/IOUtils.hpp"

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

    const std::string prevBasePath = aegis::io::getBasePath();
    aegis::io::setBasePath(std::string(P3D_DATA_DIR) + "/");
    EXPECT_EQ(getAudioFilepath(reg, AudioType::MENU, static_cast<int>(MenuAudio::TIGHTROPE)),
              std::string(P3D_DATA_DIR) + "/music/menus/title/tightrope.qoa");
    aegis::io::setBasePath(prevBasePath);
    EXPECT_EQ(getLoopStart(reg, AudioType::MENU, static_cast<int>(MenuAudio::TIGHTROPE)).raw_value(), 73572);
    EXPECT_EQ(getLoopEnd(reg, AudioType::MENU, static_cast<int>(MenuAudio::TIGHTROPE)).raw_value(), 270672);

    // Every audio entry has a valid filename and consistent loop bounds
    for (const auto* entry : *db->audio())
    {
        ASSERT_NE(entry, nullptr);
        ASSERT_NE(entry->filename(), nullptr);
        EXPECT_GT(entry->filename()->size(), 0u);
        if (entry->loop_end_raw() >= 0)
        {
            EXPECT_GT(entry->loop_end_raw(), entry->loop_start_raw());
        }
    }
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

TEST(DataDbTest, MakotoMdl3BinaryHasValidHeader)
{
    // Always verify the source GLB asset exists with a valid glTF binary header.
    std::vector<std::uint8_t> glbBuf;
    const std::string glbPath = std::string(P3D_DATA_DIR) + "/../assets/models/makoto.glb";
    ASSERT_TRUE(aegis::io::readBinaryFile(glbPath, glbBuf));
    ASSERT_GE(glbBuf.size(), 12u);
    EXPECT_EQ(std::memcmp(glbBuf.data(), "glTF", 4), 0);

    // When the asset pipeline has generated data/models/makoto.mdl3, validate its MDL3 header too.
    std::vector<std::uint8_t> buf;
    const std::string path = std::string(P3D_DATA_DIR) + "/models/makoto.mdl3";
    if (!aegis::io::readBinaryFile(path, buf))
    {
        return;
    }
    ASSERT_GE(buf.size(), sizeof(RawModelHeader));

    RawModelHeader hdr{};
    std::memcpy(&hdr, buf.data(), sizeof(RawModelHeader));
    EXPECT_EQ(std::memcmp(hdr.magic, "MDL3", 4), 0);
    EXPECT_GT(hdr.nodeCount, 0u);
    EXPECT_LE(hdr.nodeCount, MAX_NODES);
    EXPECT_GT(hdr.texCount, 0u);
    EXPECT_LE(hdr.texCount, MAX_TEXTURE_COUNT);
    EXPECT_GT(hdr.animCount, 0u);
    EXPECT_LE(hdr.animCount, MAX_ANIMATIONS);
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
        EXPECT_STREQ(animCfg->model_file_path()->c_str(), "models/makoto.mdl3");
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

TEST(DataDbTest, ReferentialIntegrityAcrossBattleDbDialogueAndDataDrivenScenes)
{
    // 1. BattleDb referential integrity (every character/persona/enemy foreign key resolves)
    entt::registry reg;
    ASSERT_TRUE(p3d::db::loadBattleDb(reg, std::string(P3D_DATA_DIR) + "/db/battle_db.bin"));
    const auto* db = p3d::db::getBattleDb(reg);
    ASSERT_NE(db, nullptr);

    for (const auto* persona : *db->personas())
    {
        ASSERT_NE(persona, nullptr);
        ASSERT_NE(persona->stats(), nullptr);
        ASSERT_NE(persona->stats()->affinities(), nullptr);
        EXPECT_EQ(persona->stats()->affinities()->size(), 11u);
        ASSERT_NE(persona->skill_ids(), nullptr);
        for (const auto* skillId : *persona->skill_ids())
        {
            ASSERT_NE(skillId, nullptr);
            EXPECT_NE(db->skills()->LookupByKey(skillId->c_str()), nullptr)
                << "Missing persona skill: " << skillId->str();
        }
    }

    for (const auto* ch : *db->characters())
    {
        ASSERT_NE(ch, nullptr);
        EXPECT_NE(db->weapons()->LookupByKey(ch->weapon_id()->c_str()), nullptr);
        EXPECT_NE(db->armours()->LookupByKey(ch->armour_id()->c_str()), nullptr);
        EXPECT_NE(db->shoes()->LookupByKey(ch->shoe_id()->c_str()), nullptr);
        EXPECT_NE(db->skills()->LookupByKey(ch->base_attack_skill_id()->c_str()), nullptr);
        ASSERT_NE(ch->persona_ids(), nullptr);
        EXPECT_GT(ch->persona_ids()->size(), 0u);
        for (const auto* pid : *ch->persona_ids())
        {
            ASSERT_NE(pid, nullptr);
            EXPECT_NE(db->personas()->LookupByKey(pid->c_str()), nullptr)
                << "Missing character persona: " << pid->str();
        }
    }

    for (const auto* enemy : *db->enemies())
    {
        ASSERT_NE(enemy, nullptr);
        ASSERT_NE(enemy->stats(), nullptr);
        ASSERT_NE(enemy->stats()->affinities(), nullptr);
        EXPECT_EQ(enemy->stats()->affinities()->size(), 11u);
        EXPECT_NE(db->armours()->LookupByKey(enemy->armour_id()->c_str()), nullptr);
        EXPECT_NE(db->shoes()->LookupByKey(enemy->shoe_id()->c_str()), nullptr);
        EXPECT_NE(db->skills()->LookupByKey(enemy->base_attack_skill_id()->c_str()), nullptr);
        if (enemy->skill_ids())
        {
            for (const auto* skillId : *enemy->skill_ids())
            {
                ASSERT_NE(skillId, nullptr);
                EXPECT_NE(db->skills()->LookupByKey(skillId->c_str()), nullptr)
                    << "Missing enemy skill: " << skillId->str();
            }
        }
    }

    // 2. Demo dialogue graph referential integrity & direct bust asset_paths
    {
        std::vector<std::uint8_t> buf;
        const auto* graph = aegis::io::loadFlatBuffer<Types::DialogueGraph>(
            std::string(P3D_DATA_DIR) + "/dialogue/demo_dialogue.bin", Types::VerifyDialogueGraphBuffer, buf);
        ASSERT_NE(graph, nullptr);
        EXPECT_NE(graph->nodes()->LookupByKey(graph->start_node()), nullptr);
        for (const auto* bust : *graph->busts())
        {
            ASSERT_NE(bust, nullptr);
            ASSERT_NE(bust->sprites(), nullptr);
            EXPECT_GT(bust->sprites()->size(), 0u);
            for (const auto* sp : *bust->sprites())
            {
                ASSERT_NE(sp, nullptr);
                ASSERT_NE(sp->asset_path(), nullptr);
                EXPECT_GT(sp->asset_path()->size(), 0u);
            }
        }
        for (const auto* node : *graph->nodes())
        {
            ASSERT_NE(node, nullptr);
            if (node->next_node() >= 0)
            {
                EXPECT_NE(graph->nodes()->LookupByKey(node->next_node()), nullptr);
            }
            if (node->prev_node() >= 0)
            {
                EXPECT_NE(graph->nodes()->LookupByKey(node->prev_node()), nullptr);
            }
            if (node->choices())
            {
                for (const auto* choice : *node->choices())
                {
                    ASSERT_NE(choice, nullptr);
                    if (choice->next_node() >= 0)
                    {
                        EXPECT_NE(graph->nodes()->LookupByKey(choice->next_node()), nullptr);
                    }
                }
            }
        }
    }

    // 3. Data-driven scene & UI parity checks (overworld camera/clips, intro sub_bldcnt, sign_contract keyboard)
    const char* overworldScenes[] = {"iwatodai_dorm", "iwatodai_streets", "paulownia_mall", "station"};
    for (const char* name : overworldScenes)
    {
        std::vector<std::uint8_t> buf;
        const auto* scene = aegis::io::loadFlatBuffer<Scenes::SceneDef>(
            std::string(P3D_DATA_DIR) + "/scenes/" + name + ".bin", Scenes::VerifySceneDefBuffer, buf);
        ASSERT_NE(scene, nullptr) << "Failed to load overworld scene: " << name;
        ASSERT_NE(scene->camera(), nullptr);
        EXPECT_EQ(scene->camera()->target_y_offset(), 410);
        bool foundAnimatedPlayer = false;
        if (scene->entities())
        {
            for (const auto* ent : *scene->entities())
            {
                if (ent && ent->animation())
                {
                    foundAnimatedPlayer = true;
                    EXPECT_EQ(ent->animation()->walk_clip_index(), 3);
                    EXPECT_EQ(ent->animation()->idle_clip_index(), 0);
                }
            }
        }
        EXPECT_TRUE(foundAnimatedPlayer) << "Missing Makoto animation entity in: " << name;
    }

    {
        std::vector<std::uint8_t> buf;
        const auto* intro = aegis::io::loadFlatBuffer<Scenes::SceneDef>(
            std::string(P3D_DATA_DIR) + "/scenes/intro.bin", Scenes::VerifySceneDefBuffer, buf);
        ASSERT_NE(intro, nullptr);
        bool foundSubBlendStep = false;
        for (const auto* step : *intro->timeline())
        {
            if (step && step->sub_bldcnt() != Nds::BlendFlags_NONE)
            {
                foundSubBlendStep = true;
            }
        }
        EXPECT_TRUE(foundSubBlendStep);
    }

    {
        std::vector<std::uint8_t> buf;
        const auto* screen = aegis::io::loadFlatBuffer<Types::UIScreenDef>(
            std::string(P3D_DATA_DIR) + "/ui/sign_contract.bin", Types::VerifyUIScreenDefBuffer, buf);
        ASSERT_NE(screen, nullptr);
        ASSERT_NE(screen->root(), nullptr);
        ASSERT_NE(screen->root()->children(), nullptr);
        bool foundNameEntry = false;
        for (const auto* w : *screen->root()->children())
        {
            if (w && w->widget_type() == Types::UIWidgetKind_UINameEntryDef)
            {
                const auto* ne = w->widget_as_UINameEntryDef();
                ASSERT_NE(ne, nullptr);
                foundNameEntry = true;
                EXPECT_STREQ(ne->prompt_line_1()->c_str(), "Enter your last name");
                EXPECT_STREQ(ne->prompt_line_2()->c_str(), "Enter your first name");
                EXPECT_STREQ(ne->confirm_label()->c_str(), "End");
                ASSERT_NE(ne->keyboard_layout(), nullptr);
                ASSERT_NE(ne->keyboard_layout()->rows(), nullptr);
                EXPECT_EQ(ne->keyboard_layout()->rows()->size(), 6u);
            }
        }
        EXPECT_TRUE(foundNameEntry);
    }
}
