add_executable(render_viewer
        main.cc
        Viewer.cc
        examples/CompressorExample.cc
        examples/BasicExample.cc
)

target_link_libraries(render_viewer
        glad
        glfw
        imgui
        ourpaint_render
)

add_custom_command(TARGET render_viewer POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_SOURCE_DIR}/src/render/shaders $<TARGET_FILE_DIR:render_viewer>/shaders
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_SOURCE_DIR}/third_party/fonts $<TARGET_FILE_DIR:render_viewer>/fonts
    COMMENT "Copy shaders and fonts"
)
