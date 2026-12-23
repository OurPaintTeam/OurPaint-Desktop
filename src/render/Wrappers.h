#ifndef OURPAINT_WRAPPERS_UTILS_H_
#define OURPAINT_WRAPPERS_UTILS_H_

#include <glad/gl.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <string>

#include "Base.h"

namespace render {

class Shader {
public:
    void setVertexShaderSource(const char* vertSrc);
    void setFragmentShaderSource(const char* fragSrc);

    bool compile();

    void clear();

    void enable();
    void disable();
    GLint uniformLocation(const char* name) const;

    void setUniformMatrix(const std::string& name, glm::mat4 matrix);
    void setUniformVector(const std::string& name, glm::vec3 vec);
    void setUniformFloat(const std::string& name, float value);
    void setUniformColor(const std::string& name, Color color);

private:
    GLuint compileShader(GLenum type, const char* src);
    bool checkProgramLink(GLuint prog);

    const char* vertSrc_ = nullptr;
    const char* fragSrc_ = nullptr;
    GLuint program_{0};
};

}

#endif // ! OURPAINT_WRAPPERS_UTILS_H_
