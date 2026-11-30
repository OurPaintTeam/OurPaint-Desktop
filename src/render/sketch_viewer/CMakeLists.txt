add_executable(sketch_viewer
    main.cc
)

target_link_libraries(sketch_viewer
        glad
        glfw
        ourpaint_core
        ourpaint_render
        #ourpaint_tessellation
)

add_custom_command(TARGET sketch_viewer POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_SOURCE_DIR}/src/render/shaders $<TARGET_FILE_DIR:sketch_viewer>/shaders
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_SOURCE_DIR}/third_party/fonts $<TARGET_FILE_DIR:sketch_viewer>/fonts
    COMMENT "Copy shaders and fonts"
)
