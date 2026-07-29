#include "ParticleSystem.h"
#include "Shader.h"

#include <glad/glad.h>

#include <cmath>

// ---------------------------------------------------------------------------
// 辅助函数
// ---------------------------------------------------------------------------
float ParticleSystem::randRange(float min, float max)
{
    std::uniform_real_distribution<float> dist(min, max);
    return dist(rng);
}

// ---------------------------------------------------------------------------
// 构造 / 析构
// ---------------------------------------------------------------------------
ParticleSystem::ParticleSystem(unsigned int amount)
    : amount(amount), splashStart(amount), rng(std::random_device{}())
{
    unsigned int total = amount + SPLASH_COUNT;
    glGenVertexArrays(1, &VAO);
    glGenBuffers(1, &VBO);

    glBindVertexArray(VAO);
    // 为所有粒子预分配缓冲（位置3 + 颜色4 + 类型1 = 8 个 float）
    glBindBuffer(GL_ARRAY_BUFFER, VBO);
    glBufferData(GL_ARRAY_BUFFER, total * 8 * sizeof(float), NULL, GL_DYNAMIC_DRAW);

    // 位置
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)0);
    // 颜色
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(3 * sizeof(float)));
    // 类型
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(7 * sizeof(float)));

    glBindVertexArray(0);

    particles.resize(total);
    vertexData.resize(total * 8);
}

ParticleSystem::~ParticleSystem()
{
    glDeleteVertexArrays(1, &VAO);
    glDeleteBuffers(1, &VBO);
}

// ---------------------------------------------------------------------------
// 初始化：在相机周围填充粒子数组（随机位置）
// ---------------------------------------------------------------------------
void ParticleSystem::Init(glm::vec3 cameraPos)
{
    for (unsigned int i = 0; i < amount; ++i)
    {
        // 默认一半雨一半雪，切换天气时两种模式立即生效
        float type = (i < amount / 2) ? 0.0f : 1.0f;
        respawnParticle(particles[i], cameraPos, type);
        // 变化初始生命值，避免同时全部消亡
        particles[i].Life = randRange(0.0f, 1.0f);
    }
    // 初始化飞溅池为死亡状态（隐藏，直到雨滴击中地面）
    for (unsigned int i = splashStart; i < splashStart + SPLASH_COUNT; ++i)
    {
        particles[i].Type = 2.0f;
        particles[i].Life = 0.0f;
        particles[i].Position = glm::vec3(0.0f, -100.0f, 0.0f);  // 屏幕外
        particles[i].Velocity = glm::vec3(0.0f);
        particles[i].Color = glm::vec4(0.7f, 0.8f, 1.0f, 0.6f);
    }
}

// ---------------------------------------------------------------------------
// 更新：移动粒子并重新生成已死亡的粒子
// ---------------------------------------------------------------------------
void ParticleSystem::Update(float deltaTime, glm::vec3 cameraPos, int weatherType)
{
    // 将 weatherType 映射为粒子类型目标：
    //   weatherType == 1 (雨) -> type 0
    //   weatherType == 2 (雪) -> type 1
    //   weatherType == 0 (晴) -> 跳过粒子模拟（由调用方处理）
    float targetType = (weatherType == 1) ? 0.0f : 1.0f;

    for (unsigned int i = 0; i < amount; ++i)
    {
        Particle& p = particles[i];

        // 强制粒子切换为当前天气类型，实现即时切换
        if (p.Type != targetType)
        {
            p.Type = targetType;
            respawnParticle(p, cameraPos, targetType);
            p.Life = 1.0f;
            continue;
        }

        if (p.Type < 0.5f)
        {
            // 雨：快速直落
            p.Position += p.Velocity * deltaTime;
            p.Life -= deltaTime * 0.3f;  // 雨粒存活约 ~3s
        }
        else
        {
            // 雪：缓慢下落并带水平漂移
            p.Position += p.Velocity * deltaTime;
            p.Position.x += std::sin(p.Position.y * 0.5f + i) * 0.5f * deltaTime;
            p.Position.z += std::cos(p.Position.y * 0.5f + i) * 0.5f * deltaTime;
            p.Life -= deltaTime * 0.15f;  // 雪粒存活约 ~6s
        }

        // 重生条件：击中地面或生命耗尽
        if (p.Position.y < 0.0f || p.Life <= 0.0f)
        {
            // 雨滴击中地面：生成飞溅水滴
            if (p.Type < 0.5f && p.Position.y < 0.0f)
            {
                int spawned = 0;
                for (unsigned int j = splashStart;
                     j < splashStart + SPLASH_COUNT && spawned < 4; ++j)
                {
                    if (particles[j].Life <= 0.0f) {
                        respawnSplash(particles[j], p.Position);
                        ++spawned;
                    }
                }
            }
            respawnParticle(p, cameraPos, p.Type);
            p.Life = 1.0f;
        }
    }

    // 更新飞溅粒子（重力 + 短寿命）
    for (unsigned int i = splashStart; i < splashStart + SPLASH_COUNT; ++i)
    {
        Particle& p = particles[i];
        if (p.Life > 0.0f) {
            p.Position += p.Velocity * deltaTime;
            p.Velocity.y -= 20.0f * deltaTime;  // 重力
            p.Life -= deltaTime * 3.0f;          // ~0.33s lifetime
            if (p.Life <= 0.0f || p.Position.y < 0.0f) {
                p.Life = 0.0f;
                p.Position = glm::vec3(0.0f, -100.0f, 0.0f);  // 隐藏
            }
        }
    }

    uploadVertexData();
}

// ---------------------------------------------------------------------------
// Draw: bind VAO and call glDrawArrays
// ---------------------------------------------------------------------------
void ParticleSystem::Draw(Shader& shader)
{
    glBindVertexArray(VAO);
    glDrawArrays(GL_POINTS, 0, amount + SPLASH_COUNT);
    glBindVertexArray(0);
}

// ---------------------------------------------------------------------------
// 内部：在相机上方重生单个粒子
// ---------------------------------------------------------------------------
void ParticleSystem::respawnParticle(Particle& p, glm::vec3 cameraPos, float type)
{
    // 在包围盒内生成：X/Z 在 [cameraPos - 15, cameraPos + 15]，Y 在 [10, 20]
    p.Position = glm::vec3(
        cameraPos.x + randRange(-15.0f, 15.0f),
        randRange(10.0f, 20.0f),
        cameraPos.z + randRange(-15.0f, 15.0f)
    );

    if (type < 0.5f)
    {
        // 雨
        p.Velocity = glm::vec3(0.0f, -20.0f, 0.0f);
        p.Color = glm::vec4(0.7f, 0.8f, 1.0f, 0.6f);   // 浅蓝色
    }
    else
    {
        // 雪
        p.Velocity = glm::vec3(0.0f, -3.0f, 0.0f);
        p.Color = glm::vec4(1.0f, 1.0f, 1.0f, 0.8f);   // 白色
    }
    p.Life = 1.0f;
    p.Type = type;
}

// 在指定地面位置生成飞溅水滴（雨滴撞击效果）
void ParticleSystem::respawnSplash(Particle& p, glm::vec3 pos)
{
    p.Position = pos;
    float angle = randRange(0.0f, 6.28318f);
    float horizSpeed = randRange(2.0f, 5.0f);
    p.Velocity = glm::vec3(
        std::cos(angle) * horizSpeed,
        randRange(3.0f, 6.0f),   // 向上
        std::sin(angle) * horizSpeed
    );
    p.Color = glm::vec4(0.7f, 0.8f, 1.0f, 0.6f);
    p.Life = 1.0f;
    p.Type = 2.0f;
}

// ---------------------------------------------------------------------------
// 内部：将粒子数据打包到 GPU 缓冲
// ---------------------------------------------------------------------------
void ParticleSystem::uploadVertexData()
{
    size_t total = particles.size();
    for (size_t i = 0; i < total; ++i)
    {
        const Particle& p = particles[i];
        size_t base = i * 8;
        vertexData[base + 0] = p.Position.x;
        vertexData[base + 1] = p.Position.y;
        vertexData[base + 2] = p.Position.z;
        vertexData[base + 3] = p.Color.r;
        vertexData[base + 4] = p.Color.g;
        vertexData[base + 5] = p.Color.b;
        vertexData[base + 6] = p.Color.a;
        vertexData[base + 7] = p.Type;
    }
    glBindBuffer(GL_ARRAY_BUFFER, VBO);
    glBufferSubData(GL_ARRAY_BUFFER, 0, total * 8 * sizeof(float), vertexData.data());
}
