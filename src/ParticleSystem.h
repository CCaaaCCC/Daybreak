#ifndef PARTICLE_SYSTEM_H
#define PARTICLE_SYSTEM_H

#include <glad/glad.h>
#include <glm/glm.hpp>

#include <vector>
#include <random>

class Shader; // 前向声明

// 单个粒子数据
struct Particle {
    glm::vec3 Position;
    glm::vec3 Velocity;
    glm::vec4 Color;
    float Life;
    float Type;   // 0 = rain, 1 = snow, 2 = splash
};

// 基于 CPU 管理的雨/雪粒子系统。
// 为了性能，使用 GL_POINTS 渲染。
class ParticleSystem
{
public:
    // amount = 主粒子槽总数（雨/雪），尾部附加 SPLASH_COUNT 个槽用于雨滴溅射
    ParticleSystem(unsigned int amount = 5000);
    ~ParticleSystem();

    // 在相机周围（重新）初始化粒子
    void Init(glm::vec3 cameraPos);

    // 推进模拟。weatherType：0 = 晴（无粒子），1 = 雨，2 = 雪
    void Update(float deltaTime, glm::vec3 cameraPos, int weatherType);

    // 使用给定着色器绘制所有活跃粒子
    void Draw(Shader& shader);

private:
    std::vector<Particle> particles;
    unsigned int amount;       // 主雨/雪粒子数
    unsigned int splashStart;  // 粒子数组中飞溅槽的起始索引
    static constexpr unsigned int SPLASH_COUNT = 500;

    unsigned int VAO, VBO;

    // 上传到 GPU 的逐顶点数据：位置(3) + 颜色(4) + 类型(1) = 8 个 float
    std::vector<float> vertexData;

    void respawnParticle(Particle& p, glm::vec3 cameraPos, float type);
    void respawnSplash(Particle& p, glm::vec3 pos);
    void uploadVertexData();
    float randRange(float min, float max);

    std::mt19937 rng;
};

#endif
