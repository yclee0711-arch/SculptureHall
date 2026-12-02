#pragma once
#include <glad/gl.h>
#include <glm/glm.hpp>
#include <string>
#include <unordered_map>

class Shader {
public:
    Shader() = default;
    bool load(const std::string& vertPath, const std::string& fragPath);
    void use() const { glUseProgram(id_); }
    GLuint id() const { return id_; }

    void set(const char* name, int v);
    void set(const char* name, float v);
    void set(const char* name, const glm::vec2& v);
    void set(const char* name, const glm::vec3& v);
    void set(const char* name, const glm::vec4& v);
    void set(const char* name, const glm::mat3& m);
    void set(const char* name, const glm::mat4& m);

private:
    GLint loc(const char* name);
    GLuint id_ = 0;
    std::unordered_map<std::string, GLint> cache_;
};
