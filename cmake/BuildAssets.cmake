if(NOT DEFINED P3D_SOURCE_DIR)
    message(FATAL_ERROR "P3D_SOURCE_DIR must be provided")
endif()

if(NOT DEFINED P3D_PYTHON_EXECUTABLE)
    message(FATAL_ERROR "P3D_PYTHON_EXECUTABLE must be provided")
endif()

if(NOT DEFINED P3D_FFMPEG_EXECUTABLE OR "${P3D_FFMPEG_EXECUTABLE}" STREQUAL "")
    set(P3D_FFMPEG_EXECUTABLE "ffmpeg")
endif()

if(NOT DEFINED P3D_GRIT_EXECUTABLE OR "${P3D_GRIT_EXECUTABLE}" STREQUAL "")
    set(P3D_GRIT_EXECUTABLE "grit")
endif()

set(ASSETS_DIR "${P3D_SOURCE_DIR}/assets")
set(DATA_DIR "${P3D_SOURCE_DIR}/data")
set(TOOLS_DIR "${P3D_SOURCE_DIR}/tools")

if(NOT DEFINED P3D_ASSET_GROUP)
    set(P3D_ASSET_GROUP "all")
endif()

string(TOLOWER "${P3D_ASSET_GROUP}" P3D_ASSET_GROUP)

function(p3d_group_enabled group out_var)
    if(P3D_ASSET_GROUP STREQUAL "all" OR P3D_ASSET_GROUP STREQUAL "${group}")
        set(${out_var} TRUE PARENT_SCOPE)
    else()
        set(${out_var} FALSE PARENT_SCOPE)
    endif()
endfunction()

function(p3d_run)
    set(options)
    set(oneValueArgs WORKING_DIRECTORY)
    set(multiValueArgs COMMAND)
    cmake_parse_arguments(PARSE_ARGV 0 ARG "${options}" "${oneValueArgs}" "${multiValueArgs}")

    if(NOT ARG_COMMAND)
        message(FATAL_ERROR "p3d_run requires COMMAND")
    endif()

    execute_process(
        COMMAND ${ARG_COMMAND}
        WORKING_DIRECTORY "${ARG_WORKING_DIRECTORY}"
        RESULT_VARIABLE p3d_result
    )

    if(NOT p3d_result EQUAL 0)
        message(FATAL_ERROR "Command failed with exit code ${p3d_result}: ${ARG_COMMAND}")
    endif()
endfunction()

function(p3d_grit_flags_for_png png out_var)
    set(grit_flags -ftb)
    get_filename_component(png_dir "${png}" DIRECTORY)
    get_filename_component(png_stem "${png}" NAME_WE)
    set(grit_file "${png_dir}/${png_stem}.grit")

    if(EXISTS "${grit_file}")
        file(STRINGS "${grit_file}" grit_lines)
        foreach(grit_line IN LISTS grit_lines)
            string(STRIP "${grit_line}" grit_line)
            if(grit_line STREQUAL "" OR grit_line MATCHES "^#")
                continue()
            endif()

            # .grit files use comments to document settings; strip inline comments before
            # converting the remaining text into grit arguments.
            string(REGEX REPLACE "[ 	]+#.*$" "" grit_line "${grit_line}")
            string(STRIP "${grit_line}" grit_line)
            if(grit_line STREQUAL "")
                continue()
            endif()

            separate_arguments(grit_line_flags UNIX_COMMAND "${grit_line}")
            list(APPEND grit_flags ${grit_line_flags})
        endforeach()
    endif()

    set(${out_var} ${grit_flags} PARENT_SCOPE)
endfunction()

p3d_group_enabled(music P3D_RUN_MUSIC)

if(P3D_RUN_MUSIC)
    # Music .mp3 -> data/music/**/*.qoa
    file(GLOB_RECURSE MP3_FILES "${ASSETS_DIR}/music/*.mp3")

    foreach(mp3 IN LISTS MP3_FILES)
        file(RELATIVE_PATH rel "${ASSETS_DIR}/music" "${mp3}")
        string(REGEX REPLACE "\\.mp3$" ".qoa" rel_qoa "${rel}")
        set(out_qoa "${DATA_DIR}/music/${rel_qoa}")
        get_filename_component(out_dir "${out_qoa}" DIRECTORY)
        file(MAKE_DIRECTORY "${out_dir}")
        p3d_run(
            WORKING_DIRECTORY "${P3D_SOURCE_DIR}"
            COMMAND "${P3D_PYTHON_EXECUTABLE}" "${TOOLS_DIR}/build_asset.py" "${mp3}" "${out_qoa}"
        )
    endforeach()
endif()

p3d_group_enabled(video P3D_RUN_VIDEO)

if(P3D_RUN_VIDEO)
    # Video .mp4 -> data/video/*.vid
    file(GLOB VIDEO_FILES "${ASSETS_DIR}/video/*.mp4")

    foreach(mp4 IN LISTS VIDEO_FILES)
        get_filename_component(stem "${mp4}" NAME_WE)
        file(MAKE_DIRECTORY "${DATA_DIR}/video")
        p3d_run(
            WORKING_DIRECTORY "${P3D_SOURCE_DIR}"
            COMMAND "${P3D_PYTHON_EXECUTABLE}" "${TOOLS_DIR}/build_asset.py" "${mp4}" "${DATA_DIR}/video/${stem}"
        )
    endforeach()
endif()

p3d_group_enabled(sfx P3D_RUN_SFX)

if(P3D_RUN_SFX)
    # SFX .wav -> data/sfx/*.wav
    file(GLOB SFX_WAV_FILES "${ASSETS_DIR}/sfx/*.wav")
    file(MAKE_DIRECTORY "${DATA_DIR}/sfx")

    foreach(wav IN LISTS SFX_WAV_FILES)
        get_filename_component(wav_name "${wav}" NAME)
        file(COPY_FILE "${wav}" "${DATA_DIR}/sfx/${wav_name}" ONLY_IF_DIFFERENT)
    endforeach()
endif()

p3d_group_enabled(models P3D_RUN_MODELS)

if(P3D_RUN_MODELS)
    file(GLOB MODEL_GLB_FILES "${ASSETS_DIR}/models/*.glb")
    file(MAKE_DIRECTORY "${DATA_DIR}/models")
    foreach(model_glb IN LISTS MODEL_GLB_FILES)
        get_filename_component(model_name "${model_glb}" NAME_WE)
        set(model_out_file "${DATA_DIR}/models/${model_name}.mdl3")

        p3d_run(
            WORKING_DIRECTORY "${ASSETS_DIR}/models"
            COMMAND "${P3D_PYTHON_EXECUTABLE}" "${TOOLS_DIR}/converters/glb2anim_model.py" "${model_glb}" "${model_out_file}"
        )
    endforeach()
endif()

p3d_group_enabled(graphics P3D_RUN_GRAPHICS)

if(P3D_RUN_GRAPHICS)
    # UI graphics PNG -> data/graphics/**/<name>/<name>.img.bin/.map.bin/.pal.bin using grit.
    # Nested self-named folder matches every UI view's loadGraphic(path + "name/name") call.
    file(GLOB_RECURSE UI_PNG_FILES "${ASSETS_DIR}/graphics/*.png")

    foreach(png IN LISTS UI_PNG_FILES)
        file(RELATIVE_PATH rel "${ASSETS_DIR}" "${png}")
        get_filename_component(rel_dir "${rel}" DIRECTORY)
        get_filename_component(stem "${png}" NAME_WE)

        set(out_dir "${DATA_DIR}/${rel_dir}/${stem}")
        file(MAKE_DIRECTORY "${out_dir}")
        p3d_grit_flags_for_png("${png}" grit_flags)

        # grit writes a multi-file bundle (.img/.map/.pal) when map/palette data is enabled.
        # Running from the destination directory lets grit derive the source basename for
        # every output without combining multiple files into one -o target.
        p3d_run(
            WORKING_DIRECTORY "${out_dir}"
            COMMAND "${P3D_GRIT_EXECUTABLE}" "${png}" ${grit_flags} -fh!
        )
    endforeach()

    # Environment texture paths resolve through IOManager's self-named fallback.
    file(GLOB_RECURSE ENV_PNG_FILES
        "${ASSETS_DIR}/environments/*.png"
    )

    foreach(png IN LISTS ENV_PNG_FILES)
        file(RELATIVE_PATH rel "${ASSETS_DIR}" "${png}")
        get_filename_component(rel_dir "${rel}" DIRECTORY)
        get_filename_component(stem "${png}" NAME_WE)

        set(out_dir "${DATA_DIR}/${rel_dir}/${stem}")
        file(MAKE_DIRECTORY "${out_dir}")
        p3d_grit_flags_for_png("${png}" grit_flags)

        p3d_run(
            WORKING_DIRECTORY "${out_dir}"
            COMMAND "${P3D_GRIT_EXECUTABLE}" "${png}" ${grit_flags} -fh!
        )
    endforeach()
endif()

p3d_group_enabled(fonts P3D_RUN_FONTS)

if(P3D_RUN_FONTS)
    # Font PNG -> data/fonts/**/*.img.bin and .pal.bin using grit with font flags
    file(GLOB_RECURSE FONT_PNG_FILES "${ASSETS_DIR}/fonts/*.png")

    foreach(png IN LISTS FONT_PNG_FILES)
        file(RELATIVE_PATH rel "${ASSETS_DIR}/fonts" "${png}")
        get_filename_component(rel_dir "${rel}" DIRECTORY)
        get_filename_component(stem "${png}" NAME_WE)

        set(out_dir "${DATA_DIR}/fonts/${rel_dir}")
        set(out_base "${out_dir}/${stem}")
        file(MAKE_DIRECTORY "${out_dir}")

        p3d_run(
            WORKING_DIRECTORY "${P3D_SOURCE_DIR}"
            COMMAND "${P3D_GRIT_EXECUTABLE}" "${png}" -ftb -gb -gB8 -fh! -o "${out_base}"
        )
    endforeach()

    # Font metadata copy .fnt -> data/fonts/**/*.fnt
    file(GLOB_RECURSE FONT_FNT_FILES "${ASSETS_DIR}/fonts/*.fnt")

    foreach(fnt IN LISTS FONT_FNT_FILES)
        file(RELATIVE_PATH rel "${ASSETS_DIR}/fonts" "${fnt}")
        set(out_fnt "${DATA_DIR}/fonts/${rel}")
        get_filename_component(out_dir "${out_fnt}" DIRECTORY)
        file(MAKE_DIRECTORY "${out_dir}")
        file(COPY_FILE "${fnt}" "${out_fnt}" ONLY_IF_DIFFERENT)
    endforeach()
endif()

message(STATUS "P3D assets pipeline completed for group: ${P3D_ASSET_GROUP}")
