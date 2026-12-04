# Compiles Persona 3 Dual FlatBuffers schemas (.fbs -> *_generated.h) and JSON data files (-> data/**/*.bin).
if(NOT TARGET host_flatc OR NOT AE_FLATC)
    message(STATUS "Skipping P3D FlatBuffers generation (bundled aegis_engine not active)")
    return()
endif()

set(P3D_FB_SCHEMA_DIR "${CMAKE_SOURCE_DIR}/source/flatbuffers")
set(P3D_FB_HDR_DIR    "${CMAKE_BINARY_DIR}/p3d_flatbuffers")
file(MAKE_DIRECTORY "${P3D_FB_HDR_DIR}")

file(GLOB_RECURSE P3D_FB_SCHEMAS CONFIGURE_DEPENDS "${P3D_FB_SCHEMA_DIR}/*.fbs")
file(GLOB_RECURSE AE_ALL_FB_SCHEMAS CONFIGURE_DEPENDS "${AE_FLATBUFFERS_SCHEMA_DIR}/*.fbs")

set(P3D_FB_OUTPUTS)

# 1. Compile P3D schemas -> C++ headers
foreach(schema IN LISTS P3D_FB_SCHEMAS)
    get_filename_component(stem "${schema}" NAME_WE)
    set(hdr "${P3D_FB_HDR_DIR}/${stem}_generated.h")
    add_custom_command(
        OUTPUT "${hdr}"
        COMMAND "${AE_FLATC}" --cpp --gen-mutable
                -I "${AE_FLATBUFFERS_SCHEMA_DIR}"
                -I "${P3D_FB_SCHEMA_DIR}"
                -o "${P3D_FB_HDR_DIR}"
                "${schema}"
        DEPENDS host_flatc ${AE_ALL_FB_SCHEMAS} ${P3D_FB_SCHEMAS}
        COMMENT "Generating FlatBuffers header ${stem}_generated.h"
        VERBATIM
    )
    list(APPEND P3D_FB_OUTPUTS "${hdr}")
endforeach()

# Helper to compile a JSON file against a schema into data/<out_rel_dir>/<stem>.bin
function(p3d_add_flatbuffer_bin schema_path json_path out_dir out_var)
    get_filename_component(stem "${json_path}" NAME_WE)
    # Preserve compound stems like makoto.meta.json -> makoto.meta.bin
    get_filename_component(fname "${json_path}" NAME)
    string(REGEX REPLACE "\\.json$" ".bin" bin_name "${fname}")
    set(bin_path "${out_dir}/${bin_name}")
    file(MAKE_DIRECTORY "${out_dir}")
    add_custom_command(
        OUTPUT "${bin_path}"
        COMMAND "${AE_FLATC}" --binary
                -I "${AE_FLATBUFFERS_SCHEMA_DIR}"
                -I "${P3D_FB_SCHEMA_DIR}"
                -o "${out_dir}"
                "${schema_path}"
                "${json_path}"
        DEPENDS host_flatc ${AE_ALL_FB_SCHEMAS} ${P3D_FB_SCHEMAS} "${json_path}"
        COMMENT "Compiling FlatBuffers binary ${bin_name}"
        VERBATIM
    )
    set(${out_var} "${${out_var}};${bin_path}" PARENT_SCOPE)
endfunction()

# 2. Asset & Battle DBs (assets/db/*.json -> data/db/*.bin)
if(EXISTS "${CMAKE_SOURCE_DIR}/assets/db/assets_db.json" AND EXISTS "${P3D_FB_SCHEMA_DIR}/assetsDb.fbs")
    p3d_add_flatbuffer_bin(
        "${P3D_FB_SCHEMA_DIR}/assetsDb.fbs"
        "${CMAKE_SOURCE_DIR}/assets/db/assets_db.json"
        "${CMAKE_SOURCE_DIR}/data/db"
        P3D_FB_OUTPUTS
    )
endif()

if(EXISTS "${CMAKE_SOURCE_DIR}/assets/db/battle_db.json" AND EXISTS "${P3D_FB_SCHEMA_DIR}/battleDb.fbs")
    p3d_add_flatbuffer_bin(
        "${P3D_FB_SCHEMA_DIR}/battleDb.fbs"
        "${CMAKE_SOURCE_DIR}/assets/db/battle_db.json"
        "${CMAKE_SOURCE_DIR}/data/db"
        P3D_FB_OUTPUTS
    )
endif()

# 3. Model metadata (assets/db/models/<name>.meta.json -> data/models/<name>/<name>.meta.bin)
file(GLOB P3D_MODEL_META_JSONS CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/assets/db/models/*.meta.json")
foreach(meta_json IN LISTS P3D_MODEL_META_JSONS)
    get_filename_component(fname "${meta_json}" NAME)
    string(REGEX REPLACE "\\.meta\\.json$" "" model_name "${fname}")
    p3d_add_flatbuffer_bin(
        "${AE_FLATBUFFERS_SCHEMA_DIR}/types/modelMeta.fbs"
        "${meta_json}"
        "${CMAKE_SOURCE_DIR}/data/models/${model_name}"
        P3D_FB_OUTPUTS
    )
endforeach()

# 4. Dialogue graphs (assets/db/dialogue/*.json -> data/dialogue/*.bin)
file(GLOB P3D_DIALOGUE_JSONS CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/assets/db/dialogue/*.json")
foreach(dlg_json IN LISTS P3D_DIALOGUE_JSONS)
    p3d_add_flatbuffer_bin(
        "${AE_FLATBUFFERS_SCHEMA_DIR}/types/dialogueTypes.fbs"
        "${dlg_json}"
        "${CMAKE_SOURCE_DIR}/data/dialogue"
        P3D_FB_OUTPUTS
    )
endforeach()

# 5. UI Screens (assets/db/ui/*.json -> data/ui/*.bin)
file(GLOB P3D_UI_JSONS CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/assets/db/ui/*.json")
foreach(ui_json IN LISTS P3D_UI_JSONS)
    p3d_add_flatbuffer_bin(
        "${AE_FLATBUFFERS_SCHEMA_DIR}/types/uiTypes.fbs"
        "${ui_json}"
        "${CMAKE_SOURCE_DIR}/data/ui"
        P3D_FB_OUTPUTS
    )
endforeach()

# 6. Scenes (assets/db/scenes/*.json -> data/scenes/*.bin)
file(GLOB P3D_SCENE_JSONS CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/assets/db/scenes/*.json")
foreach(scene_json IN LISTS P3D_SCENE_JSONS)
    p3d_add_flatbuffer_bin(
        "${P3D_FB_SCHEMA_DIR}/p3dScene.fbs"
        "${scene_json}"
        "${CMAKE_SOURCE_DIR}/data/scenes"
        P3D_FB_OUTPUTS
    )
endforeach()

# 7. Collision maps (assets/db/maps/*.json -> data/maps/*.bin)
file(GLOB P3D_MAP_JSONS CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/assets/db/maps/*.json")
foreach(map_json IN LISTS P3D_MAP_JSONS)
    p3d_add_flatbuffer_bin(
        "${AE_FLATBUFFERS_SCHEMA_DIR}/types/mapTypes.fbs"
        "${map_json}"
        "${CMAKE_SOURCE_DIR}/data/maps"
        P3D_FB_OUTPUTS
    )
endforeach()

add_custom_target(p3d_flatbuffers_gen ALL DEPENDS ${P3D_FB_OUTPUTS})

target_include_directories(p3d_game PUBLIC "${P3D_FB_HDR_DIR}")
add_dependencies(p3d_game p3d_flatbuffers_gen)

if(TARGET p3d_sdcard_image)
    add_dependencies(p3d_sdcard_image p3d_flatbuffers_gen)
endif()
