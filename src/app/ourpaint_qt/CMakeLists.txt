set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets OpenGL Network)

add_executable(ourpaint_qt
        main.cc
        Application.cc
        Controller/QtUIController.cc
        Controller/QtUIController.h
        Controller/QtUIControllerAssociation.cc
        Controller/QtUIControllerActions.cc
        Controller/QtUIControllerDocuments.cc
        Controller/QtUIControllerPrivate.cc
        Controller/QtUIControllerSave.cc
        Controller/QtUIControllerSettings.cc
        Controller/QtUIControllerTools.cc
        Controller/QtUIControllerUiState.cc
        Controller/QtUIControllerViews.cc
        Controller/QtObserverController.cc
        Controller/UIObserver.h
        Viewport/QtViewport.cc
        FileAssociation/ProjectFileAssociationManager.cc
        FileAssociation/ProjectFileAssociationManager.h
)

set(OURPAINT_BUILD_DEMO OFF)

set_target_properties(ourpaint_qt PROPERTIES OUTPUT_NAME "OurPaint")

get_target_property(qt_core_type Qt6::Core TYPE)
if (MINGW AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND qt_core_type STREQUAL "STATIC_LIBRARY")
    target_link_options(ourpaint_qt PRIVATE -static)
    # Keep the implicit MinGW runtime libraries at the end of the link line static.
    set_target_properties(ourpaint_qt PROPERTIES LINK_SEARCH_START_STATIC ON LINK_SEARCH_END_STATIC ON)
endif ()

set_target_properties(ourpaint_qt PROPERTIES UNITY_BUILD OFF)

target_link_libraries(ourpaint_qt PRIVATE
        Eigen3::Eigen
        ourpaint_project
        OurPaint::UI
        Qt6::Network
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
