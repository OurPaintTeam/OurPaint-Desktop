set(header "// Generated. Do not edit.\n#pragma once\n\nnamespace shaders {\n")

foreach(shader_file IN LISTS SHADER_FILES)
    cmake_path(GET shader_file STEM LAST_ONLY shader_name)
    cmake_path(GET shader_file EXTENSION LAST_ONLY shader_ext)
    string(REPLACE "." "_" shader_ext "${shader_ext}")

    file(READ "${shader_file}" shader_code)
    string(APPEND header "\ninline constexpr char ${shader_name}${shader_ext}[] = R\"GLSL(\n${shader_code}\n)GLSL\";\n")
endforeach()

string(APPEND header "\n} // namespace shaders\n")
file(WRITE "${OUTPUT}" "${header}")
