set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets OpenGL)

if (EMSCRIPTEN)
    qt_add_executable(ourpaint_qt)
    target_compile_definitions(ourpaint_qt PRIVATE OURPAINT_WASM)
    target_link_options(ourpaint_qt PRIVATE "SHELL:-s MIN_WEBGL_VERSION=2" "SHELL:-s MAX_WEBGL_VERSION=2")
else ()
    find_package(Qt6 6.4 REQUIRED COMPONENTS Network)
    add_executable(ourpaint_qt)
    target_link_libraries(ourpaint_qt PRIVATE Qt6::Network)
    target_sources(ourpaint_qt PRIVATE
        controller/QtUIControllerAssociation.cc
        fileAssociation/ProjectFileAssociationManager.cc
        fileAssociation/ProjectFileAssociationManager.h
    )
endif ()

target_sources(ourpaint_qt PRIVATE
        main.cc
        Application.cc
        controller/QtUIController.cc
        controller/QtUIController.h
        controller/QtUIControllerActions.cc
        controller/QtUIControllerDocuments.cc
        controller/QtUIControllerPrivate.cc
        controller/QtUIControllerSave.cc
        controller/QtUIControllerSettings.cc
        controller/QtUIControllerTools.cc
        controller/QtUIControllerUiState.cc
        controller/QtUIControllerViews.cc
        controller/QtObserverController.cc
        controller/UIObserver.cc
        controller/UIObserver.h
        viewport/QtViewport.cc
)

set_target_properties(ourpaint_qt PROPERTIES OUTPUT_NAME "ourpaint")

get_target_property(qt_core_type Qt6::Core TYPE)
option(OURPAINT_REQUIRE_STATIC_QT "Reject shared Qt in static desktop builds" OFF)
if (OURPAINT_REQUIRE_STATIC_QT AND NOT qt_core_type STREQUAL "STATIC_LIBRARY")
    message(FATAL_ERROR "OURPAINT_REQUIRE_STATIC_QT requires a Qt SDK built with BUILD_SHARED_LIBS=OFF")
endif ()
if (MINGW AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND qt_core_type STREQUAL "STATIC_LIBRARY")
    target_link_options(ourpaint_qt PRIVATE -static)
    # Keep the implicit MinGW runtime libraries at the end of the link line static.
    set_target_properties(ourpaint_qt PROPERTIES LINK_SEARCH_START_STATIC ON LINK_SEARCH_END_STATIC ON)
endif ()

if (qt_core_type STREQUAL "STATIC_LIBRARY")
    if (CMAKE_SYSTEM_NAME STREQUAL "Linux" AND TARGET Qt6::QXdgDesktopPortalThemePlugin)
        qt_import_plugins(ourpaint_qt INCLUDE Qt6::QXdgDesktopPortalThemePlugin)
    endif ()
    cmake_language(DEFER CALL qt_finalize_executable ourpaint_qt)
endif ()

set_target_properties(ourpaint_qt PROPERTIES UNITY_BUILD OFF)

target_link_libraries(ourpaint_qt PRIVATE
        Eigen3::Eigen
        ourpaint_project
        OurPaint::UI
        Qt6::Widgets
        Qt6::OpenGL
)

target_include_directories(ourpaint_qt PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
)


include(GNUInstallDirs)

if (WIN32)
    set(OURPAINT_ICON_RESOURCE_PATH "${PROJECT_SOURCE_DIR}/src/app/project/Resources/OurPaint.ico")
    configure_file("${PROJECT_SOURCE_DIR}/src/app/project/Resources/AppIcon.rc.in" AppIcon.rc @ONLY)
    target_sources(ourpaint_qt PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/AppIcon.rc")
    set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/AppIcon.rc" PROPERTIES LANGUAGE RC)
endif()

set(TYPE_OF_COMPILING BOOL 1)
if (TYPE_OF_COMPILING)
    if (CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(ourpaint_qt PRIVATE -Wall -Wextra -Wpedantic)# -Werror)
    elseif (CMAKE_CXX_COMPILER_ID MATCHES "MSVC")
        #target_compile_options(ourpaint_qt PRIVATE /W4)
    endif()
endif ()

set(TYPE_OF_OPTIMIZATION BOOL 1)
if (TYPE_OF_OPTIMIZATION)
    if (CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -Ofast")
    elseif (CMAKE_CXX_COMPILER_ID MATCHES "MSVC")
        #set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} /O2")
    endif ()
endif ()

if (EMSCRIPTEN)
    # The renderer reads these assets from the working directory in the virtual filesystem.
    file(GLOB wasm_shaders CONFIGURE_DEPENDS
        "${CMAKE_SOURCE_DIR}/src/render/shaders/*.vert"
        "${CMAKE_SOURCE_DIR}/src/render/shaders/*.frag"
    )
    set(wasm_font "${CMAKE_SOURCE_DIR}/third_party/fonts/B612/B612-Regular.ttf")
    foreach (shader IN LISTS wasm_shaders)
        get_filename_component(shader_name "${shader}" NAME)
        target_link_options(ourpaint_qt PRIVATE "SHELL:--embed-file \"${shader}@/shaders/${shader_name}\"")
    endforeach ()
    target_link_options(ourpaint_qt PRIVATE "SHELL:--embed-file \"${wasm_font}@/fonts/B612/B612-Regular.ttf\"")
    set(wasm_persistent_fs_script "${CMAKE_SOURCE_DIR}/src/app/wasm/wasm_persistent_fs.js")
    target_link_options(ourpaint_qt PRIVATE
        -lidbfs.js
        "SHELL:-sFORCE_FILESYSTEM"
        "SHELL:--pre-js \"${wasm_persistent_fs_script}\""
    )
    set_property(TARGET ourpaint_qt APPEND PROPERTY LINK_DEPENDS ${wasm_shaders} "${wasm_font}")
    set_property(TARGET ourpaint_qt APPEND PROPERTY LINK_DEPENDS "${wasm_persistent_fs_script}")
    return()
endif ()

add_custom_command(TARGET ourpaint_qt
    POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_SOURCE_DIR}/src/render/shaders
            $<TARGET_FILE_DIR:ourpaint_qt>/shaders
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_SOURCE_DIR}/third_party/fonts
            $<TARGET_FILE_DIR:ourpaint_qt>/fonts
    COMMAND ${CMAKE_COMMAND} -E make_directory
            $<TARGET_FILE_DIR:ourpaint_qt>/Resources
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${CMAKE_SOURCE_DIR}/src/app/project/Resources/OurPaint.svg
            $<TARGET_FILE_DIR:ourpaint_qt>/Resources/OurPaint.svg
    COMMENT "Copy application resources"
)
