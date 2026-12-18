add_library(ourpaint_project_io STATIC
        Project.cc
        ProjectSaveLoad.cc
        NativeFile.cc
)
target_include_directories(ourpaint_project_io PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ourpaint_project_io PUBLIC ourpaint_document PRIVATE nlohmann_json::nlohmann_json)

# Compose editor views and project storage behind the client-facing controllers.
add_library(ourpaint_project STATIC
        ApplicationPaths.cc
        DocumentView.cc
        ../editor/Settings.cc
        ../editor/UIController.cc
        ../editor/UIControllerPersistence.cc
)

if (NOT EMSCRIPTEN)
    target_sources(ourpaint_project PRIVATE ProjectFileAssociation.cc)
endif ()
target_include_directories(ourpaint_project PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ourpaint_project PUBLIC
        ourpaint_project_io
        ourpaint_editor
)

target_link_libraries(ourpaint_project PRIVATE nlohmann_json::nlohmann_json)

if (EMSCRIPTEN)
    target_compile_definitions(ourpaint_project PUBLIC OURPAINT_WASM)
elseif (WIN32)
    target_link_libraries(ourpaint_project PRIVATE advapi32 shell32)
endif ()