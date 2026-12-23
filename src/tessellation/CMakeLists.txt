add_library(ourpaint_tessellation STATIC
        Tessellation.h
        Tessellation.cc
)
target_include_directories(ourpaint_tessellation PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)
target_link_libraries(ourpaint_tessellation PUBLIC
        ourpaint_sketch
)
