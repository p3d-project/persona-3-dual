add_executable(p3d_ios MACOSX_BUNDLE ${P3D_MAIN_CPP})
target_link_libraries(p3d_ios PRIVATE p3d_game)
if(TARGET aegis::engine)
    target_link_libraries(p3d_ios PRIVATE aegis::engine)
endif()

set_target_properties(p3d_ios PROPERTIES
    OUTPUT_NAME "Persona3Dual"
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_SOURCE_DIR}/platform/ios/Info.plist.in"
    MACOSX_BUNDLE_BUNDLE_NAME "Persona 3 Dual"
    MACOSX_BUNDLE_GUI_IDENTIFIER "com.p3dproject.persona3dual"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "2.0.0"
    MACOSX_BUNDLE_BUNDLE_VERSION "1"
)

if(EXISTS "${CMAKE_SOURCE_DIR}/data")
    add_custom_command(TARGET p3d_ios POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_SOURCE_DIR}/data"
            "$<TARGET_BUNDLE_CONTENT_DIR:p3d_ios>/data"
        COMMENT "Copying game data into iOS .app bundle"
    )
endif()

if(EXISTS "${CMAKE_SOURCE_DIR}/assets/sfx")
    add_custom_command(TARGET p3d_ios POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_SOURCE_DIR}/assets/sfx"
            "$<TARGET_BUNDLE_CONTENT_DIR:p3d_ios>/data/sfx"
        COMMENT "Copying SFX WAV files into iOS .app bundle"
    )
endif()
