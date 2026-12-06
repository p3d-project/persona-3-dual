add_library(p3d_game STATIC ${P3D_GAME_LIBRARY_SOURCES})

if(P3D_BUILD_NDS)
    set(P3D_GENERATED_GAME_SOURCES
        ${P3D_GENERATED_DIALOGUE_SOURCES}
    )

    if(P3D_GENERATED_GAME_SOURCES)
        list(REMOVE_DUPLICATES P3D_GENERATED_GAME_SOURCES)

        foreach(generated_source IN LISTS P3D_GENERATED_GAME_SOURCES)
            if(generated_source)
                set_source_files_properties(${generated_source} PROPERTIES GENERATED TRUE)
                target_sources(p3d_game PRIVATE ${generated_source})
            endif()
        endforeach()
    endif()
endif()

set_target_properties(p3d_game PROPERTIES CXX_EXTENSIONS ON)
target_compile_features(p3d_game PUBLIC cxx_std_23)

if(TARGET aegis::engine)
    target_link_libraries(p3d_game PUBLIC aegis::engine)
elseif(TARGET aegis_engine)
    target_link_libraries(p3d_game PUBLIC aegis_engine)
endif()

if(TARGET p3d_qoa)
    target_link_libraries(p3d_game PUBLIC p3d_qoa)
endif()

if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.23)
    target_sources(p3d_game
        PUBLIC
        FILE_SET p3d_game_headers TYPE HEADERS
        BASE_DIRS ${CMAKE_SOURCE_DIR}/source
        FILES ${P3D_GAME_HEADERS}
    )
endif()

target_include_directories(p3d_game
    PUBLIC
    ${P3D_ENGINE_INCLUDE_DIRS}
)
