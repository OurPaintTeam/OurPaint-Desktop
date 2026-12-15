#include "Wrappers.h"

using namespace render;

// static GLuint CompileShader(const std::string &res, GLenum type) {
//     size_t size;
//     const char *resData = (const char *)Platform::LoadResource(res, &size);
//
//     // Sigh, here we go... We want to deploy to four platforms: Linux, Windows, OS X, mobile+web.
//     // These platforms are basically disjunctive in the OpenGL versions and profiles that they
//     // support: mobile+web support GLES2, Windows can only be guaranteed to support GL1 without
//     // vendor's drivers installed but supports D3D9+ natively, Linux supports GL3.2+ and/or
//     // GLES2+ depending on whether we run on X11 or Wayland, and OS X supports either a legacy
//     // profile or a GL3.2 core profile or (on 10.9+) a GL4.1 core profile.
//     // The platforms barely have a common subset of features:
//     //  * mobile+web and Windows (D3D9 through ANGLE) are strictly GLES2/GLSL1.0;
//     //  * OS X legacy compatibility profile has GLSL1.2 only shaders, and GL3.2 core profile
//     //    that has GLSL1.0 shaders compatible with GLES2 makes mandatory the use of vertex array
//     //    objects, which cannot be used in GLES2 at all; similarly GL3.2 core has GL_RED but not
//     //    GL_ALPHA whereas GLES2 has GL_ALPHA but not GL_RED.
//     //  * GTK does not work on anything prior to GL3.0/GLES2.0; it does not permit explicitly
//     //    asking for a compatibility profile, i.e. you can only ask for 3.2+; and it does not
//     //    permit asking for a GLES profile prior to GTK 3.22, which will get into Ubuntu
//     //    no earlier than late 2017. This is despite the fact that if only GTK defaulted
//     //    to the compatibility profile, everything would have just worked as Mesa is
//     //    very permissive.
//     // While we're at it, let's remember that GLES2 has *only* glDepthRangef, GL3.2 has *only*
//     // glDepthRange, and GL4.1+ has both glDepthRangef and glDepthRange. Also, that GLSL1.0
//     // makes `precision highp float;` mandatory in fragment shaders, and GLSL1.2 removes
//     // the `precision` keyword entirely, because that's clearly how minor versions work.
//     // Christ, what a trash fire.
//
//     const char *prelude;
// #if defined(HAVE_GLES)
//     prelude = R"(
// #version 100
// #define TEX_ALPHA a
// precision highp float;
// )";
// #else
//     prelude = R"(
// #version 120
// #define TEX_ALPHA r
// )";
// #endif
//     std::string src(resData, size);
//     src = prelude + src;
//
//     GLuint shader = glCreateShader(type);
//     ssassert(shader != 0, "glCreateShader failed");
//
//     const GLint   glSize[]   = { (int)src.length() };
//     const GLchar* glSource[] = { src.c_str() };
//     glShaderSource(shader, 1, glSource, glSize);
//     glCompileShader(shader);
//
//     GLint infoLen = 0;
//     glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &infoLen);
//     if(infoLen > 1) {
//         std::string infoStr(infoLen, '\0');
//         glGetShaderInfoLog(shader, infoLen, NULL, &infoStr[0]);
//         dbp(infoStr.c_str());
//     }
//
//     GLint compiled = 0;
//     glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
//     if(!compiled) {
//         dbp("Failed to compile shader:\n"
//             "----8<----8<----8<----8<----8<----\n"
//             "%s\n"
//             "----8<----8<----8<----8<----8<----\n",
//             src.c_str());
//     }
//     ssassert(compiled, "Cannot compile shader");
//
//     return shader;
// }

// void Shader::Init(const std::string &vertexRes, const std::string &fragmentRes,
//                   const std::vector<std::pair<GLuint, std::string> > &locations) {
//     GLuint vert = CompileShader(vertexRes, GL_VERTEX_SHADER);
//     GLuint frag = CompileShader(fragmentRes, GL_FRAGMENT_SHADER);
//
//     program = glCreateProgram();
//     ssassert(program != 0, "glCreateProgram failed");
//
//     glAttachShader(program, vert);
//     glAttachShader(program, frag);
//     for(const auto &l : locations) {
//         glBindAttribLocation(program, l.first, l.second.c_str());
//     }
//     glLinkProgram(program);
//
//     GLint infoLen = 0;
//     glGetProgramiv(program, GL_INFO_LOG_LENGTH, &infoLen);
//     if(infoLen > 1) {
//         std::string infoStr(infoLen, '\0');
//         glGetProgramInfoLog(program, infoLen, NULL, &infoStr[0]);
//         dbp(infoStr.c_str());
//     }
//
//     GLint linked = 0;
//     glGetProgramiv(program, GL_LINK_STATUS, &linked);
//     ssassert(linked, "Cannot link shader");
// }


void Shader::setVertexShaderSource(const char *vertSrc) {
    vertSrc_ = vertSrc;
}

void Shader::setFragmentShaderSource(const char *fragSrc) {
    fragSrc_ = fragSrc;
}

bool Shader::compile() {
    int vs = compileShader(GL_VERTEX_SHADER, vertSrc_);
    if (!vs) {
        return false;
    }

    int fs = compileShader(GL_FRAGMENT_SHADER, fragSrc_);
    if (!fs) {
        glDeleteShader(vs);
        return false;
    }

    program_ = glCreateProgram();
    glAttachShader(program_, vs);
    glAttachShader(program_, fs);
    glLinkProgram(program_);
    glDeleteShader(vs);
    glDeleteShader(fs);

    if (!checkProgramLink(program_)) {
        glDeleteProgram(program_);
        program_ = 0;
        return false;
    }
    return true;
}

void Shader::clear() {
    if (program_ != 0) {
        glDeleteProgram(program_);
        program_ = 0;
    }
}

void Shader::enable() {
    glUseProgram(program_);
}

void Shader::disable() {
    glUseProgram(0);
}

GLint Shader::uniformLocation(const char* name) const {
    return glGetUniformLocation(program_, name);
}

void Shader::setUniformMatrix(const std::string& name, glm::mat4 matrix) {
    enable();
    GLint vpLoc = glGetUniformLocation(program_, name.data());
    glUniformMatrix4fv(vpLoc, 1, GL_FALSE, glm::value_ptr(matrix));
}

void Shader::setUniformVector(const std::string& name, glm::vec3 vec) {
    enable();
    GLint colorLoc = glGetUniformLocation(program_, name.data());
    glUniform3f(colorLoc, vec.x, vec.y, vec.z);
}

void Shader::setUniformFloat(const std::string& name, float value) {
    enable();
    GLint valueLoc = glGetUniformLocation(program_, name.data());
    glUniform1f(valueLoc, value);
}

void Shader::setUniformColor(const std::string& name, Color color) {
    enable();
    GLint colorLoc = glGetUniformLocation(program_, name.data());
    glUniform4f(colorLoc, color.r, color.g, color.b, color.a);
}

GLuint Shader::compileShader(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);

    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        GLint len = 0;
        glGetShaderiv(s, GL_INFO_LOG_LENGTH, &len);
        std::string log(len, '\0');
        glGetShaderInfoLog(s, len, nullptr, log.data());
        std::fprintf(stderr, "Shader compile error:\n%s\n", log.c_str());
        glDeleteShader(s);
        return 0;
    }
    return s;
}

bool Shader::checkProgramLink(GLuint prog) {
    GLint ok = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        GLint len = 0;
        glGetProgramiv(prog, GL_INFO_LOG_LENGTH, &len);
        std::string log(len, '\0');
        glGetProgramInfoLog(prog, len, nullptr, log.data());
        std::fprintf(stderr, "Program link error:\n%s\n", log.c_str());
        return false;
    }
    return true;
}

