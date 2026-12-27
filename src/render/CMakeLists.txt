set(shader_files
        shaders/edge.vert
        shaders/edge.frag
        shaders/point.vert
        shaders/point.frag
        shaders/text.vert
        shaders/text.frag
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

set(font_file "${PROJECT_SOURCE_DIR}/third_party/fonts/osifont/osifont.ttf")
set(font_source "${CMAKE_CURRENT_BINARY_DIR}/DefaultFont.cc")
set(font_embed_script "${CMAKE_CURRENT_SOURCE_DIR}/EmbedFont.cmake")

add_custom_command(
    OUTPUT "${font_source}"
    COMMAND "${CMAKE_COMMAND}"
        "-DINPUT=${font_file}"
        "-DOUTPUT=${font_source}"
        -P "${font_embed_script}"
    DEPENDS "${font_file}" "${font_embed_script}"
    COMMENT "Embedding default font"
    VERBATIM
)

add_library(ourpaint_render STATIC
        opengl/OpenGLRenderer.cc
        opengl/OpenGLRenderTarget.cc
        Camera.cc
        Wrappers.cc
        RenderScene.cc
        TextSystem.cc
        opengl/GlyphAtlas.cc
        ${shader_header}
        ${font_source}
)

target_include_directories(ourpaint_render PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_BINARY_DIR}
        opengl
)
target_link_libraries(ourpaint_render PUBLIC
        glad
        glm::glm
        PRIVATE freetype
        ${OPENGL_LIB}
)
