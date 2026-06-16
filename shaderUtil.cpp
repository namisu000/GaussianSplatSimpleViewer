#include "shaderUtil.h"
#include <fstream>
#include <sstream>
#include <iostream>

std::string readFile(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) {
        std::cerr << "파일 열기 실패: " << path << std::endl;
        return "";
    }
    std::stringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

GLuint compileShader(const std::string& path, GLenum shaderType) {
    std::string source = readFile(path);
    const char* src = source.c_str();

    GLuint shader = glCreateShader(shaderType);
    glShaderSource(shader, 1, &src, nullptr);
    glCompileShader(shader);

    // 오류 확인
    GLint success;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
    if (!success) {
        char infoLog[1024];
        glGetShaderInfoLog(shader, 1024, nullptr, infoLog);
        std::cerr << "셰이더 컴파일 오류 (" << path << "):\n" << infoLog << std::endl;
    }

    return shader;
}

GLuint createShaderProgram(const std::string& vertPath, const std::string& geomPath, const std::string& fragPath) {
    GLuint vertexShader = compileShader(vertPath, GL_VERTEX_SHADER);
    GLuint geometryShader = compileShader(geomPath, GL_GEOMETRY_SHADER);
    GLuint fragmentShader = compileShader(fragPath, GL_FRAGMENT_SHADER);

    GLuint program = glCreateProgram();
    glAttachShader(program, vertexShader);
    glAttachShader(program, geometryShader);
    glAttachShader(program, fragmentShader);
    glLinkProgram(program);

    // 링크 오류 확인
    GLint success;
    glGetProgramiv(program, GL_LINK_STATUS, &success);
    if (!success) {
        char infoLog[1024];
        glGetProgramInfoLog(program, 1024, nullptr, infoLog);
        std::cerr << "셰이더 프로그램 링크 오류:\n" << infoLog << std::endl;
    }

    // 셰이더는 프로그램에 링크되었으므로 삭제해도 됨
    glDeleteShader(vertexShader);
    glDeleteShader(geometryShader);
    glDeleteShader(fragmentShader);

    return program;
}