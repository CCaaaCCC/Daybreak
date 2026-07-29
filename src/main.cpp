// =============================================================================
// 动态天气与昼夜交替系统
//
// 特性:
//   * 带动态天空梯度并与太阳方向对齐的 Phong 光照的昼夜循环
//   * 使用定向光渲染的地形网格
//   * CPU 驱动的粒子系统（雨/雪），使用 GL_POINTS 渲染以提高性能
//   * 第一人称相机（WASD + 鼠标 + 滚轮）
//   * Dear ImGui 调试面板：时间滑条、天气选择、FPS 显示
//   * 键盘操作：1/2/3 切换天气，SPACE 暂停/继续时间，TAB 切换光标模式
// =============================================================================

#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "Shader.h"
#include "Camera.h"
#include "ParticleSystem.h"

#include "AudioEngine.h"
#include "ModelLoader.h"

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#include <iostream>
#include <vector>
#include <cmath>
#include <random>

// 若未在 CMake 中定义着色器目录，则回退到此默认路径
#ifndef SHADER_DIR
#define SHADER_DIR "shaders"
#endif

#ifndef MODEL_DIR
// 若未在 CMake 中定义模型目录，则回退到此默认路径
#define MODEL_DIR "models"
#endif

// -----------------------------------------------------------------------------
// 全局变量
// -----------------------------------------------------------------------------
const unsigned int SCR_WIDTH = 1280;
const unsigned int SCR_HEIGHT = 720;

Camera camera(glm::vec3(0.0f, 3.5f, 10.0f), glm::vec3(0.0f, 1.0f, 0.0f), -90.0f, -40.0f);
float lastX = (float)SCR_WIDTH / 2.0f;
float lastY = (float)SCR_HEIGHT / 2.0f;

bool firstMouse = true;

float deltaTime = 0.0f;
float lastFrame = 0.0f;

// 昼夜状态
float timeOfDay = 0.0f;            // 0 .. 2*PI
bool  timePaused = true;           // 初始暂停，让用户先看到静态场景
float TIME_SPEED = 0.3f;           // 弧度/秒（非 const 以便 ImGui 可调节）

// 天气状态：0 晴，1 雨，2 雪
int   currentWeather = 0;

// 光标/UI 切换
bool cursorEnabled = false;       // 为 true 时，鼠标控制 ImGui 而非相机
bool tabHeld = false;

// -----------------------------------------------------------------------------
// 回调函数
// -----------------------------------------------------------------------------
void framebuffer_size_callback(GLFWwindow* /*window*/, int width, int height)
{
    glViewport(0, 0, width, height);
}

void mouse_callback(GLFWwindow* /*window*/, double xposIn, double yposIn)
{
    if (cursorEnabled) return;       // 当 ImGui 控件控制鼠标时忽略相机移动

    float xpos = static_cast<float>(xposIn);
    float ypos = static_cast<float>(yposIn);

    if (firstMouse)
    {
        lastX = xpos;
        lastY = ypos;
        firstMouse = false;
    }

    float xoffset = xpos - lastX;
    float yoffset = lastY - ypos;   // 方向反转：窗口坐标 y 从底部到顶部
    lastX = xpos;
    lastY = ypos;

    camera.ProcessMouseMovement(xoffset, yoffset);
}

void scroll_callback(GLFWwindow* /*window*/, double /*xoffset*/, double yoffset)
{
    if (cursorEnabled) return;
    camera.ProcessMouseScroll(static_cast<float>(yoffset));
}

// -----------------------------------------------------------------------------
// 输入处理
// -----------------------------------------------------------------------------
void processInput(GLFWwindow* window)
{
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
        glfwSetWindowShouldClose(window, true);

    // WASD 移动
    if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS)
        camera.ProcessKeyboard(FORWARD, deltaTime);
    if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS)
        camera.ProcessKeyboard(BACKWARD, deltaTime);
    if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS)
        camera.ProcessKeyboard(LEFT, deltaTime);
    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS)
        camera.ProcessKeyboard(RIGHT, deltaTime);

    // 数字键：切换天气
    if (glfwGetKey(window, GLFW_KEY_1) == GLFW_PRESS)
        currentWeather = 0;
    if (glfwGetKey(window, GLFW_KEY_2) == GLFW_PRESS)
        currentWeather = 1;
    if (glfwGetKey(window, GLFW_KEY_3) == GLFW_PRESS)
        currentWeather = 2;

    // 空格键：暂停/继续时间（边缘触发）
    static bool spaceHeld = false;
    if (glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS)
    {
        if (!spaceHeld)
        {
            timePaused = !timePaused;
            spaceHeld = true;
        }
    }
    else
    {
        spaceHeld = false;
    }

    // TAB：在 FPS 相机和 ImGui 之间切换光标模式
    if (glfwGetKey(window, GLFW_KEY_TAB) == GLFW_PRESS)
    {
        if (!tabHeld)
        {
            cursorEnabled = !cursorEnabled;
            if (cursorEnabled)
                glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
            else
            {
                glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
                firstMouse = true;
            }
            tabHeld = true;
        }
    }
    else
    {
        tabHeld = false;
    }
}

// -----------------------------------------------------------------------------
// 几何体生成器
// -----------------------------------------------------------------------------
// 构建一个 size*size 的平坦地形网格，以原点为中心。
// 顶点格式：位置(3) + 法线(3) + 纹理坐标(2) = 每顶点 8 个 float。
// 直接生成三角形（无索引缓冲）：每个四边形 6 个顶点。
static void generateTerrain(std::vector<float>& vertices, float size, int n)
{
    float half = size * 0.5f;
    for (int i = 0; i < n; ++i)
    {
        for (int j = 0; j < n; ++j)
        {
            float x0 = -half + (float)i       / n * size;
            float x1 = -half + (float)(i + 1) / n * size;
            float z0 = -half + (float)j       / n * size;
            float z1 = -half + (float)(j + 1) / n * size;

            // 三角形 1：(x0,z0) (x1,z0) (x1,z1)
            vertices.push_back(x0); vertices.push_back(0.0f); vertices.push_back(z0);
            vertices.push_back(0.0f); vertices.push_back(1.0f); vertices.push_back(0.0f);
            vertices.push_back(0.0f); vertices.push_back(0.0f);

            vertices.push_back(x1); vertices.push_back(0.0f); vertices.push_back(z0);
            vertices.push_back(0.0f); vertices.push_back(1.0f); vertices.push_back(0.0f);
            vertices.push_back(1.0f); vertices.push_back(0.0f);

            vertices.push_back(x1); vertices.push_back(0.0f); vertices.push_back(z1);
            vertices.push_back(0.0f); vertices.push_back(1.0f); vertices.push_back(0.0f);
            vertices.push_back(1.0f); vertices.push_back(1.0f);

            // 三角形 2：(x0,z0) (x1,z1) (x0,z1)
            vertices.push_back(x0); vertices.push_back(0.0f); vertices.push_back(z0);
            vertices.push_back(0.0f); vertices.push_back(1.0f); vertices.push_back(0.0f);
            vertices.push_back(0.0f); vertices.push_back(0.0f);

            vertices.push_back(x1); vertices.push_back(0.0f); vertices.push_back(z1);
            vertices.push_back(0.0f); vertices.push_back(1.0f); vertices.push_back(0.0f);
            vertices.push_back(1.0f); vertices.push_back(1.0f);

            vertices.push_back(x0); vertices.push_back(0.0f); vertices.push_back(z1);
            vertices.push_back(0.0f); vertices.push_back(1.0f); vertices.push_back(0.0f);
            vertices.push_back(0.0f); vertices.push_back(1.0f);
        }
    }
}

// 2x2x2 立方体，用作渐变天空盒外壳
static const float skyboxVertices[] = {
    -1.0f,  1.0f, -1.0f,  -1.0f, -1.0f, -1.0f,   1.0f, -1.0f, -1.0f,
     1.0f, -1.0f, -1.0f,   1.0f,  1.0f, -1.0f,  -1.0f,  1.0f, -1.0f,

    -1.0f, -1.0f,  1.0f,  -1.0f, -1.0f, -1.0f,  -1.0f,  1.0f, -1.0f,
    -1.0f,  1.0f, -1.0f,  -1.0f,  1.0f,  1.0f,  -1.0f, -1.0f,  1.0f,

     1.0f, -1.0f, -1.0f,   1.0f, -1.0f,  1.0f,   1.0f,  1.0f,  1.0f,
     1.0f,  1.0f,  1.0f,   1.0f,  1.0f, -1.0f,   1.0f, -1.0f, -1.0f,

    -1.0f, -1.0f,  1.0f,  -1.0f,  1.0f,  1.0f,   1.0f,  1.0f,  1.0f,
     1.0f,  1.0f,  1.0f,   1.0f, -1.0f,  1.0f,  -1.0f, -1.0f,  1.0f,

    -1.0f,  1.0f, -1.0f,   1.0f,  1.0f, -1.0f,   1.0f,  1.0f,  1.0f,
     1.0f,  1.0f,  1.0f,  -1.0f,  1.0f,  1.0f,  -1.0f,  1.0f, -1.0f,

    -1.0f, -1.0f, -1.0f,  -1.0f, -1.0f,  1.0f,   1.0f, -1.0f, -1.0f,
     1.0f, -1.0f, -1.0f,  -1.0f, -1.0f,  1.0f,   1.0f, -1.0f,  1.0f
};

// -----------------------------------------------------------------------------
// 昼夜计算
// -----------------------------------------------------------------------------
struct SkyState {
    glm::vec3 lightDir;
    glm::vec3 lightColor;
    glm::vec3 skyTop;
    glm::vec3 skyBottom;
};

static SkyState computeSkyState(float timeOfDay)
{
    SkyState s;

    // 太阳在 XY 平面上绕圆运动：正午 t=0，午夜 t=PI
    s.lightDir = glm::normalize(glm::vec3(std::sin(timeOfDay), std::cos(timeOfDay), 0.0f));
    float sunHeight = std::cos(timeOfDay);          // -1 .. +1
    float aboveHorizon = std::max(sunHeight, 0.0f); // 0 .. 1

    // ----- 天空渐变 -----
    glm::vec3 dayTop(0.30f, 0.60f, 1.00f);
    glm::vec3 dayBottom(0.70f, 0.85f, 1.00f);
    glm::vec3 nightTop(0.02f, 0.02f, 0.10f);
    glm::vec3 nightBottom(0.00f, 0.00f, 0.02f);
    glm::vec3 sunsetGlow(1.00f, 0.50f, 0.20f);

    s.skyTop    = glm::mix(nightTop, dayTop, aboveHorizon);
    s.skyBottom = glm::mix(nightBottom, dayBottom, aboveHorizon);

    // 太阳靠近地平线时辉光最强（|sunHeight| 较小）
    float glow = std::max(0.0f, 1.0f - std::abs(sunHeight) * 2.0f);
    s.skyBottom = glm::mix(s.skyBottom, sunsetGlow, glow * 0.75f);
    s.skyTop    = glm::mix(s.skyTop, sunsetGlow * 0.5f, glow * 0.3f);

    // ----- 光照颜色与强度 -----
    // 白天呈白色，傍晚转暖色调，强度已融入 lightColor
    s.lightColor = glm::vec3(1.0f) * aboveHorizon
                 + sunsetGlow * glow * 0.4f;

    return s;
}

// =============================================================================
// 主函数
// =============================================================================

// CPU 端复制着色器的 FBM 噪声，用于计算装饰物位置的地形高度
static float getTerrainHeight(float x, float z) {
    auto hash = [](glm::vec2 p) -> float {
        return glm::fract(glm::sin(glm::dot(p, glm::vec2(127.1f, 311.7f))) * 43758.5453123f);
    };
    auto noise = [&](glm::vec2 p) -> float {
        glm::vec2 i = glm::floor(p);
        glm::vec2 f = glm::fract(p);
        glm::vec2 u = f * f * (3.0f - 2.0f * f);
        float a = hash(i);
        float b = hash(i + glm::vec2(1.0f, 0.0f));
        float c = hash(i + glm::vec2(0.0f, 1.0f));
        float d = hash(i + glm::vec2(1.0f, 1.0f));
        return glm::mix(a, b, u.x) + (c - a) * u.y * (1.0f - u.x) + (d - b) * u.x * u.y;
    };
    auto fbm = [&](glm::vec2 p) -> float {
        float value = 0.0f;
        float amplitude = 0.5f;
        float frequency = 1.0f;
        for (int i = 0; i < 4; i++) {
            value += amplitude * noise(p * frequency);
            frequency *= 2.0f;
            amplitude *= 0.5f;
        }
        return value;
    };
    return fbm(glm::vec2(x, z) * 0.1f) * 3.0f;
}

int main()
{
    // ----- 初始化 GLFW -----
    glfwInit();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#ifdef __APPLE__
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#endif

    GLFWwindow* window = glfwCreateWindow(SCR_WIDTH, SCR_HEIGHT,
                                         "动态天气与昼夜交替系统", NULL, NULL);
    if (window == NULL)
    {
        std::cerr << "Failed to create GLFW window" << std::endl;
        glfwTerminate();
        return -1;
    }
    glfwMakeContextCurrent(window);
    glfwSetFramebufferSizeCallback(window, framebuffer_size_callback);
    glfwSetCursorPosCallback(window, mouse_callback);
    glfwSetScrollCallback(window, scroll_callback);

    // FPS 相机模式：隐藏并锁定光标
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);

    // ----- 初始化 GLAD -----
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
    {
        std::cerr << "Failed to initialize GLAD" << std::endl;
        return -1;
    }

    // ----- 初始化 Dear ImGui -----
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO(); (void)io;
    ImGui::StyleColorsDark();
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 330");

    // ----- 音频引擎 -----
    AudioEngine audio;
    if (!audio.init()) {
        std::cerr << "Warning: audio engine init failed, continuing without sound\n";
    }
    audio.setWeather(currentWeather);

    // 配置全局 OpenGL 状态
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_PROGRAM_POINT_SIZE);  // 允许顶点着色器设置 gl_PointSize（粒子系统需要）

    // ----- 着色器 -----
    Shader objectShader (SHADER_DIR "/object.vs",  SHADER_DIR "/object.fs");
    Shader skyboxShader (SHADER_DIR "/skybox.vs",  SHADER_DIR "/skybox.fs");
    Shader particleShader(SHADER_DIR "/particle.vs", SHADER_DIR "/particle.fs");
    Shader brightnessShader(SHADER_DIR "/postprocess.vs", SHADER_DIR "/brightness_extract.fs");
    Shader blurShader(SHADER_DIR "/postprocess.vs", SHADER_DIR "/blur.fs");
    Shader finalShader(SHADER_DIR "/postprocess.vs", SHADER_DIR "/final_composite.fs");

    // 设置高斯模糊权重（5 抽头，sigma ~ 1.0）
    // 与 blur.fs 中声明的 weight[5] uniform 匹配
    float blurWeights[5] = { 0.227027f, 0.1945946f, 0.1216216f, 0.054054f, 0.016216f };
    blurShader.use();
    for (int i = 0; i < 5; ++i) {
        std::string name = "weight[" + std::to_string(i) + "]";
        blurShader.setFloat(name, blurWeights[i]);
    }

    // ----- 地形几何体 -----
    std::vector<float> terrainVerts;
    generateTerrain(terrainVerts, 50.0f, 60);

    unsigned int terrainVAO, terrainVBO;
    glGenVertexArrays(1, &terrainVAO);
    glGenBuffers(1, &terrainVBO);
    glBindVertexArray(terrainVAO);
    glBindBuffer(GL_ARRAY_BUFFER, terrainVBO);
    glBufferData(GL_ARRAY_BUFFER, terrainVerts.size() * sizeof(float),
                 terrainVerts.data(), GL_STATIC_DRAW);
    // 位置(3) + 法线(3) + 纹理坐标(2) = 8 float 步长
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(6 * sizeof(float)));
    glBindVertexArray(0);
    unsigned int terrainVertexCount = static_cast<unsigned int>(terrainVerts.size() / 8);

    // ----- 天空盒几何体 -----
    unsigned int skyboxVAO, skyboxVBO;
    glGenVertexArrays(1, &skyboxVAO);
    glGenBuffers(1, &skyboxVBO);
    glBindVertexArray(skyboxVAO);
    glBindBuffer(GL_ARRAY_BUFFER, skyboxVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(skyboxVertices), skyboxVertices, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
    glBindVertexArray(0);

    // ----- 粒子系统 -----
    ParticleSystem particles(5000);
    particles.Init(camera.Position);

    // ----- 后处理帧缓冲 -----
    unsigned int framebuffer;
    unsigned int screenTexture;
    unsigned int rbo;
    glGenFramebuffers(1, &framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);

    // 创建HDR颜色纹理
    glGenTextures(1, &screenTexture);
    glBindTexture(GL_TEXTURE_2D, screenTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, SCR_WIDTH, SCR_HEIGHT, 0, GL_RGBA, GL_FLOAT, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, screenTexture, 0);

    // 创建深度缓冲
    glGenRenderbuffers(1, &rbo);
    glBindRenderbuffer(GL_RENDERBUFFER, rbo);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, SCR_WIDTH, SCR_HEIGHT);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, rbo);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::cerr << "ERROR::FRAMEBUFFER::Framebuffer is not complete!" << std::endl;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    // Bloom 帧缓冲（乒乓缓冲）
    unsigned int pingpongFBO[2];
    unsigned int pingpongColorbuffers[2];
    glGenFramebuffers(2, pingpongFBO);
    glGenTextures(2, &pingpongColorbuffers[0]);
    for (unsigned int i = 0; i < 2; i++) {
        glBindFramebuffer(GL_FRAMEBUFFER, pingpongFBO[i]);
        glBindTexture(GL_TEXTURE_2D, pingpongColorbuffers[i]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, SCR_WIDTH, SCR_HEIGHT, 0, GL_RGBA, GL_FLOAT, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, pingpongColorbuffers[i], 0);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    // ----- 阴影贴图帧缓冲（1024x1024，仅深度）-----
    const unsigned int SHADOW_WIDTH = 1024, SHADOW_HEIGHT = 1024;
    unsigned int shadowFBO;
    glGenFramebuffers(1, &shadowFBO);
    unsigned int shadowMap;
    glGenTextures(1, &shadowMap);
    glBindTexture(GL_TEXTURE_2D, shadowMap);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT, SHADOW_WIDTH, SHADOW_HEIGHT,
                 0, GL_DEPTH_COMPONENT, GL_FLOAT, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    float shadowBorderColor[] = { 1.0f, 1.0f, 1.0f, 1.0f };
    glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, shadowBorderColor);
    glBindFramebuffer(GL_FRAMEBUFFER, shadowFBO);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, shadowMap, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::cerr << "ERROR::SHADOW_FBO::Framebuffer is not complete!" << std::endl;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    // 全屏四边形
    float quadVertices[] = {
        -1.0f,  1.0f,  0.0f, 1.0f,
        -1.0f, -1.0f,  0.0f, 0.0f,
         1.0f, -1.0f,  1.0f, 0.0f,

        -1.0f,  1.0f,  0.0f, 1.0f,
         1.0f, -1.0f,  1.0f, 0.0f,
         1.0f,  1.0f,  1.0f, 1.0f
    };
    unsigned int quadVAO, quadVBO;
    glGenVertexArrays(1, &quadVAO);
    glGenBuffers(1, &quadVBO);
    glBindVertexArray(quadVAO);
    glBindBuffer(GL_ARRAY_BUFFER, quadVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quadVertices), quadVertices, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));
    glBindVertexArray(0);

    // Bloom参数
    bool bloomEnabled = true;
    float bloomStrength = 0.5f;
    float brightnessThreshold = 0.8f;
    unsigned int blurAmount = 10;  // ping-pong blur iterations

    // 云参数（传入 skybox.fs）
    float cloudDensity = 0.7f;

    // 闪电状态（仅雨天）
    float lightningIntensity = 0.0f;
    float lightningTime = 0.0f;
    float nextLightningAt = 5.0f;
    std::mt19937 lightningRng(12345);
    std::uniform_real_distribution<float> lightningIntervalDist(3.0f, 10.0f);
    std::uniform_real_distribution<float> thunderDelayDist(0.5f, 2.0f);

    // 积雪累积（仅下雪）：0..1，约 20 秒积累，约 10 秒融化
    float snowAccumulation = 0.0f;

    // 绘制全屏四边形的辅助函数（所有后处理阶段共用）
    auto renderQuad = [&]() {
        glBindVertexArray(quadVAO);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        glBindVertexArray(0);
    };

    // ----- 装饰物着色器 -----
    Shader decorationShader(SHADER_DIR "/decoration.vs", SHADER_DIR "/decoration.fs");

    // ----- 阴影贴图着色器 -----
    Shader shadowDepthShader(SHADER_DIR "/shadow_depth.vs", SHADER_DIR "/shadow_depth.fs");

    // ----- 加载外部卡通模型（Kenney Assets）-----
    // 树木/岩石使用 Nature Kit 的 OBJ（MTL 驱动纯色，无需贴图）
    // 小木屋使用 City Kit Suburban 的 GLB（需要 Textures/colormap.png）
    Model treeModel, rockModel, cabinModel;
    if (!treeModel.loadFromFile(MODEL_DIR "/tree.obj", MODEL_DIR "/")) {
        std::cerr << "Warning: failed to load tree model\n";
    }
    if (!rockModel.loadFromFile(MODEL_DIR "/rock.obj", MODEL_DIR "/")) {
        std::cerr << "Warning: failed to load rock model\n";
    }
    if (!cabinModel.loadFromFile(MODEL_DIR "/gltf/cabin/cabin.glb", MODEL_DIR "/gltf/cabin")) {
        std::cerr << "Warning: failed to load GLB cabin model\n";
    }

    // ----- 水面（30 x 20 四边形，位置+法线+纹理坐标 = 每顶点 8 个 float）-----
    Shader waterShader(SHADER_DIR "/water.vs", SHADER_DIR "/water.fs");
    const float WATER_SIZE = 30.0f;
    const float WATER_DEPTH = 20.0f;
    const float WATER_Y = -0.5f;
    std::vector<float> waterVerts;
    {
        float x0 = -WATER_SIZE * 0.5f, x1 = WATER_SIZE * 0.5f;
        float z0 = -WATER_DEPTH * 0.5f, z1 = WATER_DEPTH * 0.5f;
        // 三角形 1：(x0,z0) (x1,z0) (x1,z1)
        waterVerts.push_back(x0); waterVerts.push_back(0.0f); waterVerts.push_back(z0);
        waterVerts.push_back(0.0f); waterVerts.push_back(1.0f); waterVerts.push_back(0.0f);
        waterVerts.push_back(0.0f); waterVerts.push_back(0.0f);
        waterVerts.push_back(x1); waterVerts.push_back(0.0f); waterVerts.push_back(z0);
        waterVerts.push_back(0.0f); waterVerts.push_back(1.0f); waterVerts.push_back(0.0f);
        waterVerts.push_back(1.0f); waterVerts.push_back(0.0f);
        waterVerts.push_back(x1); waterVerts.push_back(0.0f); waterVerts.push_back(z1);
        waterVerts.push_back(0.0f); waterVerts.push_back(1.0f); waterVerts.push_back(0.0f);
        waterVerts.push_back(1.0f); waterVerts.push_back(1.0f);
        // 三角形 2：(x0,z0) (x1,z1) (x0,z1)
        waterVerts.push_back(x0); waterVerts.push_back(0.0f); waterVerts.push_back(z0);
        waterVerts.push_back(0.0f); waterVerts.push_back(1.0f); waterVerts.push_back(0.0f);
        waterVerts.push_back(0.0f); waterVerts.push_back(0.0f);
        waterVerts.push_back(x1); waterVerts.push_back(0.0f); waterVerts.push_back(z1);
        waterVerts.push_back(0.0f); waterVerts.push_back(1.0f); waterVerts.push_back(0.0f);
        waterVerts.push_back(1.0f); waterVerts.push_back(1.0f);
        waterVerts.push_back(x0); waterVerts.push_back(0.0f); waterVerts.push_back(z1);
        waterVerts.push_back(0.0f); waterVerts.push_back(1.0f); waterVerts.push_back(0.0f);
        waterVerts.push_back(0.0f); waterVerts.push_back(1.0f);
    }
    unsigned int waterVAO, waterVBO;
    glGenVertexArrays(1, &waterVAO);
    glGenBuffers(1, &waterVBO);
    glBindVertexArray(waterVAO);
    glBindBuffer(GL_ARRAY_BUFFER, waterVBO);
    glBufferData(GL_ARRAY_BUFFER, waterVerts.size() * sizeof(float),
                 waterVerts.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(6 * sizeof(float)));
    glBindVertexArray(0);
    unsigned int waterVertexCount = static_cast<unsigned int>(waterVerts.size() / 8);
    glm::mat4 waterModel = glm::translate(glm::mat4(1.0f), glm::vec3(-10.0f, WATER_Y, 5.0f));

    // ----- 生成装饰物实例 -----
    struct DecorationInstance {
        glm::mat4 model;
        glm::vec3 color;
    };

    std::vector<DecorationInstance> treeInstances;
    std::vector<DecorationInstance> rockInstances;

    std::mt19937 rng(42);
    std::uniform_real_distribution<float> posDist(-20.0f, 20.0f);
    std::uniform_real_distribution<float> scaleDist(0.8f, 1.5f);
    std::uniform_real_distribution<float> rotDist(0.0f, 6.28318f);

    // 生成20棵树
    for (int i = 0; i < 20; i++) {
        float x = posDist(rng);
        float z = posDist(rng);
        float scale = scaleDist(rng);
        float rotation = rotDist(rng);
        float h = getTerrainHeight(x, z);

        glm::mat4 model = glm::mat4(1.0f);
        model = glm::translate(model, glm::vec3(x, h, z));
        model = glm::rotate(model, rotation, glm::vec3(0.0f, 1.0f, 0.0f));
        model = glm::scale(model, glm::vec3(scale));

        treeInstances.push_back({model, glm::vec3(0.0f)}); // 颜色在渲染时单独设置
    }

    // 生成30块岩石
    std::uniform_real_distribution<float> grayDist(0.4f, 0.8f);
    for (int i = 0; i < 30; i++) {
        float x = posDist(rng);
        float z = posDist(rng);
        float scale = scaleDist(rng) * 0.7f;
        float rotation = rotDist(rng);
        float h = getTerrainHeight(x, z);

        glm::mat4 model = glm::mat4(1.0f);
        model = glm::translate(model, glm::vec3(x, h, z));
        model = glm::rotate(model, rotation, glm::vec3(0.0f, 1.0f, 0.0f));
        model = glm::scale(model, glm::vec3(scale));

        float gray = grayDist(rng);
        rockInstances.push_back({model, glm::vec3(gray)});
    }

    // 生成5个小木屋（避开水面区域 x∈[-25,5], z∈[-5,15]，放置在陆地 x∈[7,20]）
    std::vector<DecorationInstance> cabinInstances;
    std::uniform_real_distribution<float> cabinXDist(7.0f, 20.0f);
    std::uniform_real_distribution<float> cabinZDist(-18.0f, 18.0f);
    std::uniform_real_distribution<float> cabinScaleDist(0.9f, 1.3f);
    for (int i = 0; i < 5; i++) {
        float x = cabinXDist(rng);
        float z = cabinZDist(rng);
        float scale = cabinScaleDist(rng);
        float rotation = rotDist(rng);
        float h = getTerrainHeight(x, z);

        glm::mat4 model = glm::mat4(1.0f);
        model = glm::translate(model, glm::vec3(x, h, z));
        model = glm::rotate(model, rotation, glm::vec3(0.0f, 1.0f, 0.0f));
        model = glm::scale(model, glm::vec3(scale));

        cabinInstances.push_back({model, glm::vec3(0.0f)}); // 颜色由 MTL 材质决定
    }

    // ----- 渲染循环 -----
    while (!glfwWindowShouldClose(window))
    {
        float currentFrame = static_cast<float>(glfwGetTime());
        deltaTime = currentFrame - lastFrame;
        lastFrame = currentFrame;

        // 处理输入
        processInput(window);

        // 检测天气变化并通知音频引擎
        static int lastWeather = -1;
        if (currentWeather != lastWeather) {
            audio.setWeather(currentWeather);
            lastWeather = currentWeather;
        }

        // 推进一天中的时间
        if (!timePaused)
        {
            timeOfDay += deltaTime * TIME_SPEED;
            if (timeOfDay > 6.2831853f) timeOfDay -= 6.2831853f;
        }

        // 计算天空/光照状态
        SkyState sky = computeSkyState(timeOfDay);

        // 更新闪电（仅雨天）
        if (currentWeather == 1) {
            lightningTime += deltaTime;
            if (lightningTime > nextLightningAt) {
                lightningIntensity = 1.0f;
                lightningTime = 0.0f;
                nextLightningAt = lightningIntervalDist(lightningRng);
                // 延迟触发雷声（光线先于声音到达观察者）
                audio.triggerThunder(thunderDelayDist(lightningRng));
            }
            lightningIntensity *= std::exp(-deltaTime * 4.0f);  // 快速指数衰减
        } else {
            lightningIntensity = 0.0f;
        }

        // 更新积雪累积（下雪时增加，否则融化）
        if (currentWeather == 2) {
            snowAccumulation = std::min(1.0f, snowAccumulation + deltaTime * 0.05f);
        } else {
            snowAccumulation = std::max(0.0f, snowAccumulation - deltaTime * 0.1f);
        }

        // 更新音频引擎（平滑增益、雷声倒计时）
        audio.update(deltaTime);

        // 计算依赖天气的雾效（雨天：更浓 + 冷色调）
        float currentFogDensity = (currentWeather == 1) ? 0.035f : 0.02f;
        glm::vec3 currentFogColor = sky.skyBottom;
        if (currentWeather == 1) {
            currentFogColor = glm::mix(currentFogColor, glm::vec3(0.4f, 0.45f, 0.5f), 0.5f);
        }

        // 本帧共享的投影/视图矩阵
        glm::mat4 projection = glm::perspective(glm::radians(camera.Zoom),
            (float)SCR_WIDTH / (float)SCR_HEIGHT, 0.1f, 100.0f);
        glm::mat4 view = camera.GetViewMatrix();

        // ----- 0. 阴影通道：从光源视角渲染深度到阴影贴图 -----
        glm::mat4 lightProjection = glm::ortho(-35.0f, 35.0f, -35.0f, 35.0f, 0.1f, 100.0f);
        glm::mat4 lightView = glm::lookAt(
            -sky.lightDir * 30.0f,  // 沿光照方向的位置（太阳在场景的 -lightDir 方向）
            glm::vec3(0.0f),
            glm::vec3(0.0f, 1.0f, 0.0f)
        );
        glm::mat4 lightSpaceMatrix = lightProjection * lightView;

        glViewport(0, 0, SHADOW_WIDTH, SHADOW_HEIGHT);
        glBindFramebuffer(GL_FRAMEBUFFER, shadowFBO);
        glClear(GL_DEPTH_BUFFER_BIT);
        glEnable(GL_CULL_FACE);
        glCullFace(GL_FRONT);  // 减少阴影偏移伪影

        shadowDepthShader.use();
        shadowDepthShader.setMat4("lightSpaceMatrix", lightSpaceMatrix);

        // 地形（带 getHeight() 位移）
        shadowDepthShader.setBool("isTerrain", true);
        shadowDepthShader.setMat4("model", glm::mat4(1.0f));
        glBindVertexArray(terrainVAO);
        glDrawArrays(GL_TRIANGLES, 0, terrainVertexCount);

        // 装饰物（无位移）
        shadowDepthShader.setBool("isTerrain", false);
        for (const auto& inst : treeInstances)  treeModel.drawShadow(shadowDepthShader, inst.model);
        for (const auto& inst : rockInstances)  rockModel.drawShadow(shadowDepthShader, inst.model);
        for (const auto& inst : cabinInstances) cabinModel.drawShadow(shadowDepthShader, inst.model);
        glBindVertexArray(0);

        glDisable(GL_CULL_FACE);  // 恢复默认状态
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, SCR_WIDTH, SCR_HEIGHT);

        // ----- 1. 渲染场景到帧缓冲 -----
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        // 绘制天空盒
        glDepthMask(GL_FALSE);
        glDepthFunc(GL_LEQUAL);
        skyboxShader.use();
        skyboxShader.setMat4("view", view);
        skyboxShader.setMat4("projection", projection);
        skyboxShader.setVec3("topColor", sky.skyTop);
        skyboxShader.setVec3("bottomColor", sky.skyBottom);
        skyboxShader.setFloat("timeOfDay", timeOfDay);
        skyboxShader.setFloat("cloudDensity", cloudDensity);
        glBindVertexArray(skyboxVAO);
        glDrawArrays(GL_TRIANGLES, 0, 36);
        glBindVertexArray(0);
        glDepthFunc(GL_LESS);
        glDepthMask(GL_TRUE);

        // 绘制地形
        objectShader.use();
        glm::mat4 model = glm::mat4(1.0f);
        objectShader.setMat4("projection", projection);
        objectShader.setMat4("view", view);
        objectShader.setMat4("model", model);
        objectShader.setVec3("viewPos", camera.Position);
        objectShader.setVec3("lightDir", sky.lightDir);
        objectShader.setVec3("lightColor", sky.lightColor);
        objectShader.setVec3("fogColor", currentFogColor);
        objectShader.setFloat("fogDensity", currentFogDensity);
        objectShader.setMat4("lightSpaceMatrix", lightSpaceMatrix);
        glActiveTexture(GL_TEXTURE3);
        glBindTexture(GL_TEXTURE_2D, shadowMap);
        objectShader.setInt("shadowMap", 3);
        objectShader.setFloat("snowAccumulation", snowAccumulation);
        objectShader.setInt("weatherType", currentWeather);
        glBindVertexArray(terrainVAO);
        glDrawArrays(GL_TRIANGLES, 0, terrainVertexCount);
        glBindVertexArray(0);

        // 绘制水面（半透明，在不透明地形之后）
        waterShader.use();
        waterShader.setMat4("view", view);
        waterShader.setMat4("projection", projection);
        waterShader.setMat4("model", waterModel);
        waterShader.setVec3("skyTopColor", sky.skyTop);
        waterShader.setVec3("skyBottomColor", sky.skyBottom);
        waterShader.setVec3("fogColor", currentFogColor);
        waterShader.setFloat("fogDensity", currentFogDensity);
        waterShader.setVec3("viewPos", camera.Position);
        waterShader.setFloat("time", currentFrame);
        glBindVertexArray(waterVAO);
        glDrawArrays(GL_TRIANGLES, 0, waterVertexCount);
        glBindVertexArray(0);

        // 绘制粒子
        if (currentWeather != 0)
        {
            particles.Update(deltaTime, camera.Position, currentWeather);
            particleShader.use();
            particleShader.setMat4("view", view);
            particleShader.setMat4("projection", projection);
            particles.Draw(particleShader);
        }

        // 绘制装饰物
        decorationShader.use();
        decorationShader.setMat4("view", view);
        decorationShader.setMat4("projection", projection);
        decorationShader.setVec3("lightDir", sky.lightDir);
        decorationShader.setVec3("lightColor", sky.lightColor);
        decorationShader.setVec3("viewPos", camera.Position);
        decorationShader.setVec3("fogColor", currentFogColor);
        decorationShader.setFloat("fogDensity", currentFogDensity);
        decorationShader.setMat4("lightSpaceMatrix", lightSpaceMatrix);
        glActiveTexture(GL_TEXTURE3);
        glBindTexture(GL_TEXTURE_2D, shadowMap);
        decorationShader.setInt("shadowMap", 3);

        for (const auto& inst : treeInstances)  treeModel.draw(decorationShader, inst.model);
        for (const auto& inst : rockInstances)  rockModel.draw(decorationShader, inst.model);
        for (const auto& inst : cabinInstances) cabinModel.draw(decorationShader, inst.model);
        glBindVertexArray(0);

        // ----- 2. Bloom 后处理 -----
        // 步骤 1：亮度提取 -> pingpongFBO[0]
        glBindFramebuffer(GL_FRAMEBUFFER, pingpongFBO[0]);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        brightnessShader.use();
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, screenTexture);
        brightnessShader.setInt("sceneTexture", 0);
        brightnessShader.setFloat("brightnessThreshold", brightnessThreshold);
        renderQuad();

        // 步骤 2：乒乓高斯模糊（blurAmount 次迭代）
        bool horizontal = true;
        bool firstIteration = true;
        blurShader.use();
        for (unsigned int i = 0; i < blurAmount; ++i) {
            glBindFramebuffer(GL_FRAMEBUFFER, pingpongFBO[horizontal]);
            blurShader.setInt("horizontal", horizontal ? 1 : 0);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D,
                firstIteration ? pingpongColorbuffers[0] : pingpongColorbuffers[!horizontal]);
            blurShader.setInt("image", 0);
            renderQuad();
            horizontal = !horizontal;
            firstIteration = false;
        }

        // 步骤 3：最终合成到默认帧缓冲（Reinhard 色调映射 + Gamma 校正）
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        finalShader.use();
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, screenTexture);
        finalShader.setInt("sceneTexture", 0);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, pingpongColorbuffers[!horizontal]);
        finalShader.setInt("bloomTexture", 1);
        finalShader.setFloat("exposure", 1.0f);
        finalShader.setFloat("bloomStrength", bloomEnabled ? bloomStrength : 0.0f);
        finalShader.setFloat("lightningIntensity", lightningIntensity);
        renderQuad();

        // ----- 3. ImGui 渲染（在默认帧缓冲之上绘制）-----
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(280, 340), ImGuiCond_FirstUseEver);
        ImGui::Begin("Weather System Debug");

        ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
        ImGui::Separator();

        ImGui::SliderFloat("Time", &timeOfDay, 0.0f, 6.28318f);
        ImGui::Checkbox("Pause Time", &timePaused);
        ImGui::SliderFloat("Time Speed", &TIME_SPEED, 0.0f, 2.0f);

        const char* weatherItems[] = { "Sunny", "Rain", "Snow" };
        ImGui::Combo("Weather", &currentWeather, weatherItems, 3);

        ImGui::Separator();
        ImGui::Checkbox("Bloom", &bloomEnabled);
        ImGui::SliderFloat("Bloom Strength", &bloomStrength, 0.0f, 2.0f);
        ImGui::SliderFloat("Bloom Threshold", &brightnessThreshold, 0.0f, 2.0f);

        ImGui::Separator();
        ImGui::SliderFloat("Cloud Density", &cloudDensity, 0.0f, 1.0f);

        ImGui::Separator();
        ImGui::Text("Snow Accum: %.2f", snowAccumulation);

        ImGui::Separator();
        static float volume = 0.5f;
        ImGui::SliderFloat("Volume", &volume, 0.0f, 1.0f);
        audio.setVolume(volume);

        ImGui::End();
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    // ----- 清理资源 -----
    glDeleteVertexArrays(1, &terrainVAO);
    glDeleteBuffers(1, &terrainVBO);
    glDeleteVertexArrays(1, &skyboxVAO);
    glDeleteBuffers(1, &skyboxVBO);
    glDeleteVertexArrays(1, &waterVAO);
    glDeleteBuffers(1, &waterVBO);
    glDeleteVertexArrays(1, &quadVAO);
    glDeleteBuffers(1, &quadVBO);

    // 外部 OBJ 模型
    treeModel.cleanup();
    rockModel.cleanup();
    cabinModel.cleanup();

    // 后处理资源
    glDeleteFramebuffers(1, &framebuffer);
    glDeleteTextures(1, &screenTexture);
    glDeleteRenderbuffers(1, &rbo);
    glDeleteFramebuffers(2, pingpongFBO);
    glDeleteTextures(2, pingpongColorbuffers);

    // 阴影资源
    glDeleteFramebuffers(1, &shadowFBO);
    glDeleteTextures(1, &shadowMap);

    // 音频引擎
    audio.shutdown();

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();

    glfwTerminate();
    return 0;
}
