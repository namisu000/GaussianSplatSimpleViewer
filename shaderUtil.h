#pragma once
#include <GL/glew.h>
#include <string>

GLuint compileShader(const std::string& path, GLenum shaderType);
GLuint createShaderProgram(const std::string& vertPath, const std::string& geomPath, const std::string& fragPath);


