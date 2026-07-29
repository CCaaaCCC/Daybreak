#ifndef MODEL_LOADER_H
#define MODEL_LOADER_H

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <string>
#include <vector>

class Shader;  // 前向声明，避免循环 include

// 单个材质组对应的 OpenGL 几何资源
struct Mesh {
    unsigned int VAO = 0;
    unsigned int VBO = 0;
    unsigned int vertexCount = 0;

    // 材质数据（OBJ 的 MTL Kd 或 GLTF 的 baseColorFactor）
    glm::vec3 baseColor = glm::vec3(1.0f);

    // 贴图（GLTF 模型使用；OBJ 模型通常为 0）
    unsigned int diffuseMap = 0;  // baseColorTexture
    unsigned int normalMap = 0;   // normalTexture
    bool hasDiffuseMap = false;
    bool hasNormalMap = false;
};

// 一个完整模型，包含一个或多个 Mesh（按材质分组）
struct Model {
    std::vector<Mesh> meshes;

    // 根据扩展名自动选择加载器：.obj / .gltf / .glb
    // baseDir 为 MTL/纹理搜索目录
    bool loadFromFile(const std::string& path, const std::string& baseDir);

    // 主场景绘制：设置 model + 逐 mesh 设置 baseColor + 绑定贴图
    void draw(const Shader& shader, const glm::mat4& model) const;

    // 阴影 pass 绘制：仅设置 model，逐 mesh 绘制深度
    void drawShadow(const Shader& shader, const glm::mat4& model) const;

    // 释放 VAO/VBO/纹理资源
    void cleanup();
};

#endif // MODEL_LOADER_H
