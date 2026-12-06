add_executable(p3d_3ds ${P3D_MAIN_CPP})
target_link_libraries(p3d_3ds PRIVATE p3d_game)
if(TARGET aegis::engine)
    target_link_libraries(p3d_3ds PRIVATE aegis::engine)
endif()
set_target_properties(p3d_3ds PROPERTIES
    OUTPUT_NAME "${P3D_NAME}"
    SUFFIX ".elf"
)

if(COMMAND ctr_create_3dsx)
    ctr_create_3dsx(p3d_3ds
        TITLE "Persona 3 Dual"
        DESCRIPTION "Memento Mori."
        AUTHOR "The P3D Project"
    )
endif()
