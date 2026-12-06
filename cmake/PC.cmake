add_executable(p3d_pc ${P3D_MAIN_CPP})
target_link_libraries(p3d_pc PRIVATE p3d_game)
set_target_properties(p3d_pc PROPERTIES
    OUTPUT_NAME "${P3D_NAME}-pc"
)
