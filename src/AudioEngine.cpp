#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"

#include "AudioEngine.h"

#include <cmath>
#include <iostream>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// 音频输出常量
static constexpr unsigned int kSampleRate = 44100;
static constexpr unsigned int kChannels = 2;

// =============================================================================
// 构造 / 析构
// =============================================================================

AudioEngine::AudioEngine() {}

AudioEngine::~AudioEngine() {
    shutdown();
}

// =============================================================================
// 生命周期管理
// =============================================================================

bool AudioEngine::init() {
    device_ = new ma_device();

    ma_device_config config = ma_device_config_init(ma_device_type_playback);
    config.playback.format = ma_format_f32;
    config.playback.channels = kChannels;
    config.sampleRate = kSampleRate;
    config.dataCallback = &AudioEngine::dataCallback;
    config.pUserData = this;

    ma_result result = ma_device_init(NULL, &config, device_);
    if (result != MA_SUCCESS) {
        std::cerr << "Warning: ma_device_init failed (" << result
                  << "), continuing without sound.\n";
        delete device_;
        device_ = nullptr;
        return false;
    }

    result = ma_device_start(device_);
    if (result != MA_SUCCESS) {
        std::cerr << "Warning: ma_device_start failed (" << result
                  << "), continuing without sound.\n";
        ma_device_uninit(device_);
        delete device_;
        device_ = nullptr;
        return false;
    }

    return true;
}

void AudioEngine::shutdown() {
    if (device_) {
        ma_device_uninit(device_);
        delete device_;
        device_ = nullptr;
    }
}

// =============================================================================
// 公开控制接口（从主线程调用）
// =============================================================================

void AudioEngine::setWeather(int weather) {
    std::lock_guard<std::mutex> lock(mutex_);
    currentWeather_ = weather;
    switch (weather) {
        case 1: // 雨：大雨 + 微风
            rainTargetGain_ = 0.40f;
            windTargetGain_ = 0.05f;
            break;
        case 2: // 雪：寒风，无雨
            rainTargetGain_ = 0.0f;
            windTargetGain_ = 0.30f;
            break;
        default: // 晴：静音
            rainTargetGain_ = 0.0f;
            windTargetGain_ = 0.0f;
            break;
    }
}

void AudioEngine::triggerThunder(float delaySec) {
    std::lock_guard<std::mutex> lock(mutex_);
    thunderDelay_ = delaySec;
}

void AudioEngine::setVolume(float v) {
    std::lock_guard<std::mutex> lock(mutex_);
    volume_ = (v < 0.0f) ? 0.0f : (v > 1.0f ? 1.0f : v);
}

void AudioEngine::update(float deltaTime) {
    std::lock_guard<std::mutex> lock(mutex_);

    // 以平滑方式朝目标增益过渡（时间常数约为 0.5s）
    float alpha = 1.0f - std::exp(-deltaTime * 2.0f);
    rainGain_ += (rainTargetGain_ - rainGain_) * alpha;
    windGain_ += (windTargetGain_ - windGain_) * alpha;

    // 雷声倒计时处理
    if (thunderDelay_ > 0.0f) {
        thunderDelay_ -= deltaTime;
        if (thunderDelay_ <= 0.0f) {
            thunderEnvelope_ = 1.0f; // 开始轰鸣
            thunderDelay_ = -1.0f;
        }
    }
}

// =============================================================================
// 噪声生成器
// =============================================================================

float AudioEngine::whiteNoise() {
    // 简单 LCG（Numerical Recipes 常量），返回 -1..1
    lcgState_ = lcgState_ * 1103515245u + 12345u;
    return (float)((lcgState_ >> 16) & 0xFFFF) / 32768.0f - 1.0f;
}

float AudioEngine::pinkNoise() {
    // Paul Kellet 粉红噪声算法（改进版，7 阶段）
    float white = whiteNoise();
    pinkState_[0] = 0.99886f * pinkState_[0] + white * 0.0555179f;
    pinkState_[1] = 0.99332f * pinkState_[1] + white * 0.0750759f;
    pinkState_[2] = 0.96900f * pinkState_[2] + white * 0.1538520f;
    pinkState_[3] = 0.86650f * pinkState_[3] + white * 0.3104856f;
    pinkState_[4] = 0.55000f * pinkState_[4] + white * 0.5329522f;
    pinkState_[5] = -0.7616f * pinkState_[5] - white * 0.0168980f;
    float pink = pinkState_[0] + pinkState_[1] + pinkState_[2] +
                 pinkState_[3] + pinkState_[4] + pinkState_[5] +
                 pinkState_[6] + white * 0.5362f;
    pinkState_[6] = white * 0.115926f;
    return pink * 0.11f;
}

// =============================================================================
// 音频合成（由音频线程调用）
// =============================================================================

void AudioEngine::generateFrames(float* out, unsigned int frameCount) {
    // 预计算滤波系数（单极低通：y += a*(x-y)）
    const float rainAlpha =
        1.0f - std::exp(-2.0f * (float)M_PI * 2000.0f / (float)kSampleRate);
    const float windAlpha =
        1.0f - std::exp(-2.0f * (float)M_PI * 500.0f / (float)kSampleRate);
    const float thunderNoiseAlpha =
        1.0f - std::exp(-2.0f * (float)M_PI * 300.0f / (float)kSampleRate);

    // 风的 LFO：0.2 Hz，每采样推进相位
    const float windLfoInc = 0.2f * 2.0f * (float)M_PI / (float)kSampleRate;
    // 雷声正弦：80Hz
    const float thunderPhaseInc = 80.0f * 2.0f * (float)M_PI / (float)kSampleRate;
    // 雷声包络的指数衰减（时间常数约 1.5s）
    const float thunderDecayPerSample = std::exp(-2.0f / (float)kSampleRate);

    for (unsigned int i = 0; i < frameCount; ++i) {
        float sample = 0.0f;

        // ----- 雨声：白噪声 + 低通 + 轻微嘶声 -----
        if (rainGain_ > 0.0001f) {
            float wn = whiteNoise();
            rainFilterState_ += rainAlpha * (wn - rainFilterState_);
            // 混合滤波声（主体）与原始声（嘶嘶）以增加质感
            float rain = rainFilterState_ * 0.75f + wn * 0.15f;
            sample += rain * rainGain_ * volume_;
        }

        // ----- 风声：粉红噪声 + 低通 + LFO 幅度调制 -----
        if (windGain_ > 0.0001f) {
            float pn = pinkNoise();
            windFilterState_ += windAlpha * (pn - windFilterState_);
            // LFO 在 0.5 到 1.0 之间连续变化幅度
            float lfo = 0.75f + 0.25f * std::sin(windLfoPhase_);
            windLfoPhase_ += windLfoInc;
            if (windLfoPhase_ > 2.0f * (float)M_PI)
                windLfoPhase_ -= 2.0f * (float)M_PI;
            sample += windFilterState_ * windGain_ * volume_ * lfo;
        }

        // ----- 雷声：80Hz 正弦 + 滤波噪声，指数包络 -----
        if (thunderEnvelope_ > 0.0005f) {
            float rumble = std::sin(thunderPhase_);
            thunderPhase_ += thunderPhaseInc;
            if (thunderPhase_ > 2.0f * (float)M_PI)
                thunderPhase_ -= 2.0f * (float)M_PI;

            float tn = whiteNoise();
            thunderNoiseState_ += thunderNoiseAlpha * (tn - thunderNoiseState_);

            float thunder = rumble * 0.6f + thunderNoiseState_ * 0.8f;
            sample += thunder * thunderEnvelope_ * volume_ * 0.7f;

            thunderEnvelope_ *= thunderDecayPerSample;
        }

        // 钳制以避免削波
        if (sample > 1.0f) sample = 1.0f;
        if (sample < -1.0f) sample = -1.0f;

        // 将单声道样本写入两个声道
        out[i * kChannels + 0] = sample;
        out[i * kChannels + 1] = sample;
    }
}

// =============================================================================
// miniaudio 设备回调（在音频线程上运行）
// =============================================================================

void AudioEngine::dataCallback(ma_device* pDevice, void* pOutput,
                               const void* pInput, unsigned int frameCount) {
    (void)pInput;
    AudioEngine* self = static_cast<AudioEngine*>(pDevice->pUserData);
    if (!self || !pOutput) return;

    std::lock_guard<std::mutex> lock(self->mutex_);
    self->generateFrames(static_cast<float*>(pOutput), frameCount);
}
