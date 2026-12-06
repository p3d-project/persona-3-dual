add_executable(p3d_web ${P3D_MAIN_CPP})
target_link_libraries(p3d_web PRIVATE p3d_game)

set_target_properties(p3d_web PROPERTIES
    OUTPUT_NAME "index"
    SUFFIX ".html"
)

set(P3D_WEB_SHELL_FILE "${CMAKE_SOURCE_DIR}/platform/web/shell.html")

if(NOT EXISTS "${CMAKE_SOURCE_DIR}/data/video/intro.vid" OR NOT EXISTS "${CMAKE_SOURCE_DIR}/data/graphics")
    message(WARNING "Compiled game assets appear missing under ${CMAKE_SOURCE_DIR}/data/. "
                    "Build assets first via: cmake --preset host-assets && cmake --build --preset build-assets")
endif()

set_property(TARGET p3d_web APPEND PROPERTY LINK_DEPENDS "${P3D_WEB_SHELL_FILE}")

target_link_options(p3d_web PRIVATE
    -sUSE_WEBGL2=1
    -sFULL_ES3=1
    -sALLOW_MEMORY_GROWTH=1
    -sINITIAL_MEMORY=67108864
    -Wno-version-check
    "--shell-file=${P3D_WEB_SHELL_FILE}"
)

if(EXISTS "${CMAKE_SOURCE_DIR}/data")
    target_link_options(p3d_web PRIVATE
        "SHELL:--preload-file ${CMAKE_SOURCE_DIR}/data@/data"
        "SHELL:--exclude-file ${CMAKE_SOURCE_DIR}/data/log.txt"
        "SHELL:--exclude-file ${CMAKE_SOURCE_DIR}/data/save"
    )
endif()

if(EXISTS "${CMAKE_SOURCE_DIR}/assets/sfx")
    target_link_options(p3d_web PRIVATE
        "SHELL:--preload-file ${CMAKE_SOURCE_DIR}/assets/sfx@/data/sfx"
    )
endif()
