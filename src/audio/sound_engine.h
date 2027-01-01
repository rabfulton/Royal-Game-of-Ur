#pragma once

#include "score.h"

#include <QAudioSink>
#include <QIODevice>
#include <QObject>

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <random>
#include <vector>

namespace ur::audio {

struct DiceAcoustics {
    float delayMs;
    float gain;
};

// Real-time physical-modelling (modal synthesis) sound engine for the Ur set:
// tetrahedral stone dice on natural cedar wood, shell counters on inlaid plaques,
// captures, rosettes, and subtle tactile feedback. Leaves music cleanly separate.
class SoundEngine : public QObject
{
    Q_OBJECT

public:
    explicit SoundEngine(QObject *parent = nullptr);
    ~SoundEngine() override;

    bool isAvailable() const noexcept { return m_available; }

    float effectsVolume() const noexcept { return m_volume.load(); }
    void setEffectsVolume(float volume);

    void setCue(Cue cue);
    void setMusicVolume(float volume);
    float musicVolume() const noexcept { return m_musicVolume.load(); }

    bool muted() const noexcept { return m_muted.load(); }
    void setMuted(bool muted);

    // Physical tabletop & set sound triggers (worldX in mm, roughly -160..+160 for stereo pan).
    void playDiceToss(float worldX = 0.0f);
    void playDiceImpact(float intensity, float worldX, float pitchScale,
                        bool isRockSettle, DiceAcoustics room);
    void playDiceClink(float intensity, float worldX);
    void playCounterSelect(float worldX);
    void playCounterSlide(float worldX);
    void playCounterPlace(float worldX, bool isRosette, bool isFinish);
    void playCounterKnock(float worldX);
    void playCounterReturn(float worldX);
    void playBlocked(float worldX = 0.0f);

private:
    struct Mode {
        float re{1.0f};
        float im{0.0f};
        float rot_re{1.0f};
        float rot_im{0.0f};
        float gain{0.0f};
    };

    struct ModalVoice {
        bool active{false};
        int mode_count{0};
        std::array<Mode, 8> modes{};
        // Short contact transient / friction noise burst
        float noise_amp{0.0f};
        float noise_decay{0.995f};
        float noise_lp{0.0f};
        float noise_highpass{0.82f};
        float noise_alpha{0.3f};
        float noise_hp_prev{0.0f};
        int delay_samples{0};
        int remaining_samples{0};
        float pan_l{0.707f};
        float pan_r{0.707f};
    };

    struct PluckVoice {
        bool active{false};
        std::array<float, 256> buf{};
        int length{0};
        int pos{0};
        float prev{0.0f};
        float frac{0.0f};
        float frac_state{0.0f};
        float damp{0.35f};
        float decay{0.997f};
        float gain{0.18f};
        int delay_samples{0};
        int remaining_samples{0};
        int attack_samples{72};
        int elapsed_samples{0};
        float pan_l{0.707f};
        float pan_r{0.707f};
    };

    class SynthDevice : public QIODevice {
    public:
        explicit SynthDevice(SoundEngine *owner);
        qint64 readData(char *data, qint64 maxlen) override;
        qint64 writeData(const char *, qint64) override { return 0; }
        qint64 bytesAvailable() const override { return 4096 + QIODevice::bytesAvailable(); }
        bool isSequential() const override { return true; }

    private:
        SoundEngine *m_owner;
    };

    void playStoneClick(float intensity, float worldX, float delay, bool inHand);
    void playRosette(float worldX);
    void spawnVoice(const ModalVoice &voice);
    void spawnPluck(float freqHz, float delaySec, float gain, float decaySec,
                    float brightness, float panWorldX);
    void renderStereoInt16(std::int16_t *out, int frames);
    static void computePan(float worldX, float &panL, float &panR);
    void configureMode(Mode &m, float freqHz, float decaySeconds, float gain) const;

    static constexpr int kSampleRate = 48000;
    static constexpr int kMaxVoices = 32;
    static constexpr int kMaxPlucks = 16;

    std::array<ModalVoice, kMaxVoices> m_voices{};
    std::array<PluckVoice, kMaxPlucks> m_plucks{};
    std::mutex m_mutex;
    std::mt19937 m_rng;
    std::uint32_t m_noiseState{0x12345678u};

    std::atomic<float> m_volume{0.82f};
    std::atomic<bool> m_muted{false};
    bool m_available{false};

    std::atomic<float> m_musicVolume{0.45f};
    std::unique_ptr<Score> m_score;
    std::unique_ptr<SynthDevice> m_device;
    std::unique_ptr<QAudioSink> m_sink;
};

} // namespace ur::audio
