add_library(ourpaint_tessellation STATIC
        Tessellation.h
        Tessellation.cc
)
add_library(OurPaint::Tessellation ALIAS ourpaint_tessellation)
target_compile_features(ourpaint_tessellation PUBLIC cxx_std_20)
target_include_directories(ourpaint_tessellation PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(ourpaint_tessellation PUBLIC OurPaint::Sketch)
