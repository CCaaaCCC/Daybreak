#ifndef AUDIO_ENGINE_H
#define AUDIO_ENGINE_H

#include <mutex>

// 前向声明：避免在此头文件中包含 miniaudio.h
struct ma_device;

// AudioEngine：为天气系统生成过程性声音
// 生成雨声（白噪声 + 低通），风声（粉红噪声 + LFO），以及雷声（低频正弦 + 滤波噪声 + 指数包络）
// 通过自定义 miniaudio 播放设备回调输出音频。
class AudioEngine {
public:
    AudioEngine();
    ~AudioEngine();

    // 初始化播放设备。失败返回 false（程序将继续运行但不输出声音）。
    bool init();
    void shutdown();

    // 0 = 晴（静音），1 = 雨，2 = 雪（风声）
    void setWeather(int weather);
    // 在 delaySec 秒后触发一次雷声
    void triggerThunder(float delaySec);
    // 总音量 0..1
    void setVolume(float v);
    // 每帧更新：平滑增益，雷声倒计时。应从主线程调用。
    void update(float deltaTime);

private:
    // 填充 PCM 输出缓冲（在 audio 线程下调用，受 mutex_ 保护）
    void generateFrames(float* out, unsigned int frameCount);
    // miniaudio 设备回调
    static void dataCallback(ma_device* pDevice, void* pOutput,
                             const void* pInput, unsigned int frameCount);

    ma_device* device_ = nullptr;
    std::mutex mutex_;

    // 天气状态
    int currentWeather_ = 0;   // 0 晴，1 雨，2 雪
    float volume_ = 0.5f;

    // 雨声：白噪声 -> 单极低通（约 2000Hz）
    float rainGain_ = 0.0f;
    float rainTargetGain_ = 0.0f;
    float rainFilterState_ = 0.0f;

    // 风声：粉红噪声 -> 单极低通（约 500Hz） -> LFO 幅度调制
    float windGain_ = 0.0f;
    float windTargetGain_ = 0.0f;
    float windFilterState_ = 0.0f;
    float windLfoPhase_ = 0.0f;

    // 雷声：80Hz 正弦 + 滤波噪声，指数衰减包络
    float thunderDelay_ = -1.0f;      // 倒计时；<=0 表示无待处理雷声
    float thunderEnvelope_ = 0.0f;    // 包络幅度
    float thunderPhase_ = 0.0f;       // 正弦相位
    float thunderNoiseState_ = 0.0f;  // 雷声裂纹的低通滤波状态

    // 噪声生成器
    unsigned int lcgState_ = 12345u;
    float pinkState_[7] = {0};
    float whiteNoise();
    float pinkNoise();
};

#endif
