#include "Shader.h"
#include <glm/gtc/type_ptr.hpp>
#include <fstream>
#include <iostream>
#include <sstream>

static std::string readFile(const std::string& path) {
    std::ifstream in(path);
    if (!in) {
        std::cerr << "[Shader] cannot open " << path << "\n";
        return {};
    }
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

static GLuint compile(GLenum type, const std::string& src, const std::string& path) {
    GLuint s = glCreateShader(type);
    const char* p = src.c_str();
    glShaderSource(s, 1, &p, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        std::cerr << "[Shader] compile error in " << path << ":\n" << log << "\n";
    }
    return s;
}

bool Shader::load(const std::string& vertPath, const std::string& fragPath) {
    std::string vs = readFile(vertPath), fs = readFile(fragPath);
    if (vs.empty() || fs.empty()) return false;

    GLuint v = compile(GL_VERTEX_SHADER, vs, vertPath);
    GLuint f = compile(GL_FRAGMENT_SHADER, fs, fragPath);
    id_ = glCreateProgram();
    glAttachShader(id_, v);
    glAttachShader(id_, f);
    glLinkProgram(id_);
    glDeleteShader(v);
    glDeleteShader(f);

    GLint ok = 0;
    glGetProgramiv(id_, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetProgramInfoLog(id_, sizeof(log), nullptr, log);
        std::cerr << "[Shader] link error:\n" << log << "\n";
        return false;
    }
    cache_.clear();
    return true;
}

GLint Shader::loc(const char* name) {
    auto it = cache_.find(name);
    if (it != cache_.end()) return it->second;
    GLint l = glGetUniformLocation(id_, name);
    cache_[name] = l;
    return l;
}

void Shader::set(const char* name, int v) { glUniform1i(loc(name), v); }
void Shader::set(const char* name, float v) { glUniform1f(loc(name), v); }
void Shader::set(const char* name, const glm::vec2& v) { glUniform2fv(loc(name), 1, glm::value_ptr(v)); }
void Shader::set(const char* name, const glm::vec3& v) { glUniform3fv(loc(name), 1, glm::value_ptr(v)); }
void Shader::set(const char* name, const glm::vec4& v) { glUniform4fv(loc(name), 1, glm::value_ptr(v)); }
void Shader::set(const char* name, const glm::mat3& m) { glUniformMatrix3fv(loc(name), 1, GL_FALSE, glm::value_ptr(m)); }
void Shader::set(const char* name, const glm::mat4& m) { glUniformMatrix4fv(loc(name), 1, GL_FALSE, glm::value_ptr(m)); }
