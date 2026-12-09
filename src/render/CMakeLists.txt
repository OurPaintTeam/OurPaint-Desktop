set(shader_files
        shaders/line.vert
        shaders/line.frag
)
set(shader_header "${CMAKE_CURRENT_BINARY_DIR}/Shaders.h")
set(embed_script "${CMAKE_CURRENT_SOURCE_DIR}/EmbedShaders.cmake")

add_custom_command(
    OUTPUT "${shader_header}"
    COMMAND "${CMAKE_COMMAND}"
        "-DSHADER_FILES=${shader_files}"
        "-DOUTPUT=${shader_header}"
        -P "${embed_script}"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    DEPENDS ${shader_files} "${embed_script}"
    VERBATIM
)

add_library(ourpaint_render STATIC
        OpenGL3dRenderer.cc
        Camera3D.cc
        Wrappers.cc
        "${shader_header}"
)

target_include_directories(ourpaint_render PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_BINARY_DIR}
)

target_link_libraries(ourpaint_render PUBLIC
        glad
        glm::glm
        ${OPENGL_LIB}
)
