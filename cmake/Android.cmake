add_library(p3d_android SHARED ${P3D_MAIN_CPP})
target_link_libraries(p3d_android PRIVATE p3d_game)
if(TARGET aegis::engine)
    target_link_libraries(p3d_android PRIVATE aegis::engine)
endif()
set_target_properties(p3d_android PROPERTIES
    OUTPUT_NAME "main"
)
