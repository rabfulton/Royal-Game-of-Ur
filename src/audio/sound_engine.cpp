#include "sound_engine.h"

#include <QAudioDevice>
#include <QAudioFormat>
#include <QMediaDevices>
#include <QFile>
#include <QtEndian>

#include <algorithm>
#include <cmath>
#include <optional>

namespace ur::audio {

namespace {

constexpr float kTwoPi = 6.28318530717958647692f;

inline float next_noise(std::uint32_t &state) noexcept
{
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return static_cast<float>(static_cast<std::int32_t>(state)) * (1.0f / 2147483648.0f);
}

// Canonical PCM16 WAVs produced by the music tool, embedded by CMake.
std::optional<Score::Bank> loadScore()
{
    Score::Bank bank;
    constexpr std::array names{"courtyard", "opening", "crossing", "homeward", "victory", "cast"};
    static_assert(names.size() == static_cast<int>(Cue::Count));
    for (size_t i = 0; i < names.size(); ++i) {
        QFile file(QStringLiteral(":/music/%1.wav").arg(names[i]));
        if (!file.open(QIODevice::ReadOnly))
            return std::nullopt;
        const QByteArray data = file.readAll();
        const auto *p = data.constData();
        if (data.size() <= 44 || !data.startsWith("RIFF") || data.mid(8, 8) != "WAVEfmt "
            || qFromLittleEndian<quint16>(p + 20) != 1 || qFromLittleEndian<quint16>(p + 22) != 2
            || qFromLittleEndian<quint32>(p + 24) != Score::rate || qFromLittleEndian<quint16>(p + 34) != 16
            || data.mid(36, 4) != "data" || qFromLittleEndian<quint32>(p + 40) != data.size() - 44
            || (data.size() - 44) % 4 != 0)
            return std::nullopt;
        const auto frames = (data.size() - 44) / 4;
        if ((i < static_cast<int>(Cue::Victory) && frames != Score::loopFrames(static_cast<Cue>(i)))
            || (i == static_cast<int>(Cue::Victory) && frames < 2 * Score::beat))
            return std::nullopt;
        bank[i].resize(frames * 2);
        qFromLittleEndian<qint16>(p + 44, frames * 2, bank[i].data());
    }
    return bank;
}

} // namespace

SoundEngine::SynthDevice::SynthDevice(SoundEngine *owner)
    : QIODevice(owner), m_owner(owner)
{
    open(QIODevice::ReadOnly | QIODevice::Unbuffered);
}

qint64 SoundEngine::SynthDevice::readData(char *data, qint64 maxlen)
{
    const int frames = static_cast<int>(maxlen / (2 * static_cast<qint64>(sizeof(std::int16_t))));
    if (frames <= 0)
        return 0;
    m_owner->renderStereoInt16(reinterpret_cast<std::int16_t *>(data), frames);
    return static_cast<qint64>(frames) * 2 * static_cast<qint64>(sizeof(std::int16_t));
}

SoundEngine::SoundEngine(QObject *parent)
    : QObject(parent)
    , m_rng(std::random_device{}())
{
    if (qEnvironmentVariableIsSet("UR_NO_AUDIO"))
        return;
    const QAudioDevice dev = QMediaDevices::defaultAudioOutput();
    if (dev.isNull())
        return;

    QAudioFormat fmt;
    fmt.setSampleRate(kSampleRate);
    fmt.setChannelCount(2);
    fmt.setSampleFormat(QAudioFormat::Int16);
    if (!dev.isFormatSupported(fmt))
        return;

    static_assert(kSampleRate == Score::rate);
    if (auto bank = loadScore())
        m_score = std::make_unique<Score>(std::move(*bank));

    m_device = std::make_unique<SynthDevice>(this);
    m_sink = std::make_unique<QAudioSink>(dev, fmt, this);
    m_sink->setBufferSize(kSampleRate * 2 * static_cast<int>(sizeof(std::int16_t)) / 30);
    m_sink->start(m_device.get());
    m_available = (m_sink->error() == QAudio::NoError);
}

SoundEngine::~SoundEngine()
{
    if (m_sink)
        m_sink->stop();
}

void SoundEngine::setEffectsVolume(float volume)
{
    m_volume.store(std::clamp(volume, 0.0f, 1.0f));
}

void SoundEngine::setCue(Cue cue)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_score)
        m_score->request(cue);
}

void SoundEngine::setMusicVolume(float volume)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_musicVolume = std::clamp(volume, 0.f, 1.f);
    if (m_score)
        m_score->setVolume(m_musicVolume);
}

void SoundEngine::setMuted(bool muted)
{
    m_muted.store(muted);
}

void SoundEngine::computePan(float worldX, float &panL, float &panR)
{
    const float pan = std::clamp(worldX / 220.0f, -0.60f, 0.60f);
    const float angle = (pan + 1.0f) * 0.25f * 3.14159265f;
    panL = std::cos(angle);
    panR = std::sin(angle);
}

void SoundEngine::configureMode(Mode &m, float freqHz, float decaySeconds, float gain) const
{
    const float w = kTwoPi * std::clamp(freqHz, 45.0f, 15000.0f) / static_cast<float>(kSampleRate);
    const float r = std::exp(-6.907755f / std::max(0.0015f, decaySeconds * static_cast<float>(kSampleRate)));
    m.re = 0.0f;
    m.im = 1.0f;
    m.rot_re = r * std::cos(w);
    m.rot_im = r * std::sin(w);
    m.gain = gain;
}

void SoundEngine::spawnVoice(const ModalVoice &voice)
{
    if (!m_available || m_muted.load())
        return;
    std::lock_guard<std::mutex> lock(m_mutex);
    int slot = -1;
    int lowestRem = 1 << 30;
    for (int i = 0; i < kMaxVoices; ++i) {
        if (!m_voices[static_cast<std::size_t>(i)].active) {
            slot = i;
            break;
        }
        if (m_voices[static_cast<std::size_t>(i)].remaining_samples < lowestRem) {
            lowestRem = m_voices[static_cast<std::size_t>(i)].remaining_samples;
            slot = i;
        }
    }
    if (slot >= 0) {
        m_voices[static_cast<std::size_t>(slot)] = voice;
        m_voices[static_cast<std::size_t>(slot)].active = true;
    }
}

void SoundEngine::spawnPluck(float freqHz, float delaySec, float gain, float decaySec,
                             float brightness, float panWorldX)
{
    if (!m_available || m_muted.load())
        return;

    const float damp = std::clamp(0.46f - brightness * 0.24f, 0.18f, 0.48f);
    // Account for the ~damp-sample phase delay of the 1-pole loop damping filter.
    const float exactPeriod = static_cast<float>(kSampleRate) / std::clamp(freqHz, 210.0f, 2200.0f) - damp;
    const int length = std::clamp(static_cast<int>(exactPeriod), 16, 250);
    const float frac = std::clamp(exactPeriod - static_cast<float>(length), 0.0f, 0.99f);

    PluckVoice p;
    p.length = length;
    p.frac = frac;
    p.gain = gain;
    p.damp = damp;
    // Per-cycle feedback loss matching target RT60 (~60 dB decay in decaySec).
    const float cycles = std::max(8.0f, decaySec * freqHz);
    p.decay = std::exp(-6.907755f / cycles);
    p.delay_samples = std::max(0, static_cast<int>(delaySec * kSampleRate));
    p.remaining_samples = static_cast<int>((decaySec + 0.18f) * kSampleRate);
    computePan(panWorldX, p.pan_l, p.pan_r);

    // Start the string as a triangle pulled towards the bridge. A little
    // filtered noise gives each release a different fingertip sound.
    const float pick = 0.37f - 0.24f * brightness;
    std::uniform_real_distribution<float> noise(-1.0f, 1.0f);
    float lp = 0.0f;
    float mean = 0.0f;
    for (int i = 0; i < length; ++i) {
        const float x = static_cast<float>(i) / length;
        const float displacement = x < pick ? x / pick : (1.0f - x) / (1.0f - pick);
        lp += 0.4f * (noise(m_rng) - lp);
        const float sample = 2.0f * displacement - 1.0f + lp * (0.15f + brightness * 0.52f);
        p.buf[static_cast<std::size_t>(i)] = sample;
        mean += sample;
    }
    mean /= static_cast<float>(length);
    for (int i = 0; i < length; ++i)
        p.buf[static_cast<std::size_t>(i)] -= mean;

    std::lock_guard<std::mutex> lock(m_mutex);
    int slot = -1;
    int lowestRem = 1 << 30;
    for (int i = 0; i < kMaxPlucks; ++i) {
        if (!m_plucks[static_cast<std::size_t>(i)].active) {
            slot = i;
            break;
        }
        if (m_plucks[static_cast<std::size_t>(i)].remaining_samples < lowestRem) {
            lowestRem = m_plucks[static_cast<std::size_t>(i)].remaining_samples;
            slot = i;
        }
    }
    if (slot >= 0) {
        m_plucks[static_cast<std::size_t>(slot)] = p;
        m_plucks[static_cast<std::size_t>(slot)].active = true;
    }
}

void SoundEngine::playDiceToss(float worldX)
{
    if (m_score) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_score->cast();
    }

    // A loose, muffled rattle centred on the hand as the stones separate.
    std::uniform_real_distribution<float> spacing(0.013f, 0.032f);
    float delay = 0.0f;
    for (int k = 0; k < 3; ++k) {
        playStoneClick(0.31f - 0.065f * k, worldX + (k - 1) * 9.0f, delay, true);
        delay += spacing(m_rng);
    }
}

void SoundEngine::playDiceImpact(float intensity, float worldX, float pitchScale,
                                 bool isRockSettle, DiceAcoustics room)
{
    // The simulation already supplies each bounce and each tip onto a resting face.
    // A glancing edge excites more of the stone and less of the cedar beneath it.
    const float amp = std::clamp(intensity, 0.04f, 1.0f);
    const float edge = std::uniform_real_distribution<float>(0.0f, 1.0f)(m_rng);
    const float wood = amp * (isRockSettle ? 0.34f : 1.12f - 0.48f * edge);
    const float stone = amp * (0.46f + 0.53f * edge);
    const float pitch = pitchScale * std::uniform_real_distribution<float>(0.95f, 1.05f)(m_rng);

    ModalVoice v;
    computePan(worldX, v.pan_l, v.pan_r);
    v.mode_count = 8;
    // Keep the table's resonances common to all the dice.
    configureMode(v.modes[0], 171.f, 0.067f, 0.13f * wood);
    configureMode(v.modes[1], 327.f, 0.035f, 0.17f * wood);
    configureMode(v.modes[2], 576.f, 0.031f, -(0.12f + 0.09f * edge) * wood);
    configureMode(v.modes[3], 938.f, 0.021f, 0.13f * wood);

    configureMode(v.modes[4], 1520.f * pitch, 0.016f, 0.15f * stone);
    configureMode(v.modes[5], 2680.f * pitch, 0.011f, 0.17f * stone);
    configureMode(v.modes[6], 4130.f * pitch, 0.006f, -0.13f * stone);
    configureMode(v.modes[7], 6180.f * pitch, 0.004f, 0.08f * stone);
    v.noise_amp = 0.76f * stone;
    v.noise_decay = std::exp(-1.0f / ((0.006f - 0.003f * edge) * kSampleRate));
    v.noise_alpha = 0.12f + 0.17f * amp;
    v.noise_highpass = 0.14f;
    v.remaining_samples = static_cast<int>(0.07f * kSampleRate);
    spawnVoice(v);

    if (isRockSettle)
        return;

    // A second edge can brush the table a few milliseconds into a firm landing.
    if (amp > 0.4f && edge < 0.55f)
        playStoneClick(0.27f * amp, worldX, 0.004f + 0.012f * edge, false);

    // Drop the two highest stone modes and diffuse the contact noise
    // for early reflections from opposite sides of the room.
    const auto reflect = [&](float delayMs, float gain, float side) {
        ModalVoice r = v;
        computePan(side - worldX * 0.3f, r.pan_l, r.pan_r);
        r.delay_samples = static_cast<int>(delayMs * kSampleRate / 1000.f);
        r.mode_count = 6;
        for (auto &mode : r.modes)
            mode.gain *= gain;
        r.noise_amp *= 1.5f * gain;
        r.noise_alpha = 0.085f;
        r.noise_decay = std::exp(-1.0f / (0.016f * kSampleRate));
        r.remaining_samples = static_cast<int>(0.11f * kSampleRate);
        spawnVoice(r);
    };
    const float side = worldX < 0.f ? 110.f : -110.f;
    reflect(room.delayMs, room.gain, side);
    reflect(2.3f * room.delayMs, 0.55f * room.gain, -side);
}

void SoundEngine::playDiceClink(float intensity, float worldX)
{
    playStoneClick(intensity, worldX, 0.0f, false);
}

void SoundEngine::playStoneClick(float intensity, float worldX, float delay, bool inHand)
{
    const float amp = std::clamp(intensity, 0.05f, 0.9f);
    const float pitch = std::uniform_real_distribution<float>(0.94f, 1.06f)(m_rng)
                        * (inHand ? 0.84f : 1.0f);

    ModalVoice v;
    computePan(worldX, v.pan_l, v.pan_r);
    v.delay_samples = static_cast<int>(delay * kSampleRate);
    v.mode_count = 4;
    configureMode(v.modes[0], 2110.f * pitch, 0.010f, 0.23f * amp);
    configureMode(v.modes[1], 3520.f * pitch, 0.008f, 0.22f * amp);
    configureMode(v.modes[2], 5270.f * pitch, 0.005f, 0.13f * amp);
    configureMode(v.modes[3], 6890.f * pitch, 0.003f, 0.08f * amp);
    v.noise_amp = amp * 0.42f;
    v.noise_decay = std::exp(-1.0f / (0.0025f * kSampleRate));
    v.noise_alpha = inHand ? 0.32f : 0.46f;
    v.noise_highpass = 0.4f;
    v.remaining_samples = static_cast<int>(0.025f * kSampleRate);
    spawnVoice(v);
}

void SoundEngine::playCounterSelect(float worldX)
{
    ModalVoice v;
    computePan(worldX, v.pan_l, v.pan_r);
    v.mode_count = 4;
    configureMode(v.modes[0], 340.0f, 0.022f, 0.10f);
    configureMode(v.modes[1], 1680.0f, 0.010f, 0.14f);
    configureMode(v.modes[2], 3040.0f, 0.0065f, 0.10f);
    configureMode(v.modes[3], 4720.0f, 0.0045f, 0.06f);
    v.noise_amp = 0.14f;
    v.noise_decay = std::exp(-1.0f / (0.0016f * kSampleRate));
    v.noise_alpha = 0.48f;
    v.remaining_samples = static_cast<int>(0.045f * kSampleRate);
    spawnVoice(v);
}

void SoundEngine::playCounterSlide(float worldX)
{
    // Subtle shell disc gliding lightly over inlaid shell plaque.
    ModalVoice v;
    computePan(worldX, v.pan_l, v.pan_r);
    v.mode_count = 2;
    configureMode(v.modes[0], 1380.0f, 0.012f, 0.025f);
    configureMode(v.modes[1], 2620.0f, 0.008f, 0.018f);
    v.noise_amp = 0.075f;
    v.noise_decay = std::exp(-1.0f / (0.048f * kSampleRate));
    v.noise_alpha = 0.28f;
    v.remaining_samples = static_cast<int>(0.12f * kSampleRate);
    spawnVoice(v);
}

void SoundEngine::playCounterPlace(float worldX, bool isRosette, bool isFinish)
{
    std::uniform_real_distribution<float> jitter(0.95f, 1.05f);
    const float j = jitter(m_rng);

    // Hollow inlaid wooden Ur box + polished shell counter landing knock.
    ModalVoice place;
    computePan(worldX, place.pan_l, place.pan_r);
    place.mode_count = 6;
    const float boxFreq = isFinish ? 142.0f : 210.0f;
    configureMode(place.modes[0], boxFreq * j, 0.068f, 0.30f);
    configureMode(place.modes[1], (boxFreq * 1.82f) * j, 0.044f, 0.20f);
    configureMode(place.modes[2], 690.0f * j, 0.024f, 0.13f);
    configureMode(place.modes[3], 1880.0f * j, 0.011f, 0.20f);
    configureMode(place.modes[4], 3240.0f * j, 0.007f, 0.15f);
    configureMode(place.modes[5], 5050.0f * j, 0.005f, 0.09f);
    place.noise_amp = 0.34f;
    place.noise_decay = std::exp(-1.0f / (0.0022f * kSampleRate));
    place.noise_alpha = 0.45f;
    place.remaining_samples = static_cast<int>(0.11f * kSampleRate);
    spawnVoice(place);

    if (isRosette)
        playRosette(worldX);
}

void SoundEngine::playRosette(float worldX)
{
    // Roll up the lyre strings in the score's tuning (A4 = 441 Hz).
    struct HarpString {
        float hz;
        float delaySec;
        float gain;
        float decaySec;
        float brightness;
        float panOffset;
    };
    constexpr std::array<HarpString, 5> kFlourish{{
        {294.0f, 0.023f, 0.100f, 1.35f, 0.45f, -45.0f}, // D4
        {441.0f, 0.082f, 0.113f, 1.54f, 0.55f, -22.0f}, // A4
        {590.0f, 0.136f, 0.126f, 1.92f, 0.45f,   0.0f}, // D5
        {701.0f, 0.184f, 0.071f, 1.34f, 0.56f,  22.0f}, // F5
        {882.0f, 0.269f, 0.106f, 1.95f, 0.36f,  42.0f}, // A5
    }};

    constexpr float kRosetteLevel = 0.55f;
    std::uniform_real_distribution<float> uTune(0.999f, 1.001f);
    std::uniform_real_distribution<float> uTime(-0.002f, 0.002f);
    for (const auto &s : kFlourish) {
        const float f = s.hz * uTune(m_rng);
        const float d = s.delaySec + uTime(m_rng);
        spawnPluck(f, d, s.gain * kRosetteLevel, s.decaySec, s.brightness, worldX + s.panOffset);
    }
    // Faint sympathetic strings ring across the soundboard.
    spawnPluck(587.0f, 0.158f, 0.035f * kRosetteLevel, 1.90f, 0.24f, -worldX * 0.5f + 30.0f);
    spawnPluck(886.0f, 0.302f, 0.035f * kRosetteLevel, 2.30f, 0.20f, -worldX * 0.5f - 30.0f);

    // The low D resonates with the initial knock.
    ModalVoice body;
    computePan(worldX * 0.65f, body.pan_l, body.pan_r);
    body.mode_count = 3;
    configureMode(body.modes[0], 147.0f, 1.23f, 0.095f * kRosetteLevel);
    configureMode(body.modes[1], 296.0f, 0.95f, 0.038f * kRosetteLevel);
    configureMode(body.modes[2], 441.0f, 0.30f, 0.024f * kRosetteLevel);
    body.remaining_samples = static_cast<int>(1.25f * kSampleRate);
    spawnVoice(body);

    // Let the D5 overtones ring out near the peak of the 330 ms flower pulse.
    ModalVoice glint;
    computePan(worldX * 0.5f, glint.pan_l, glint.pan_r);
    glint.mode_count = 5;
    configureMode(glint.modes[0], 1179.0f, 1.75f, 0.031f);
    configureMode(glint.modes[1], 1184.0f, 1.25f, 0.018f);
    configureMode(glint.modes[2], 1769.0f, 1.20f, 0.021f);
    configureMode(glint.modes[3], 2960.0f, 0.55f, 0.014f);
    configureMode(glint.modes[4], 4740.0f, 0.22f, 0.008f);
    glint.delay_samples = static_cast<int>(0.157f * kSampleRate);
    glint.remaining_samples = static_cast<int>(1.75f * kSampleRate);
    spawnVoice(glint);
}

void SoundEngine::playCounterKnock(float worldX)
{
    const float j = std::uniform_real_distribution<float>(0.95f, 1.05f)(m_rng);
    ModalVoice knock;
    computePan(worldX, knock.pan_l, knock.pan_r);
    knock.mode_count = 4;
    configureMode(knock.modes[0], 2450.0f * j, 0.011f, 0.30f);
    configureMode(knock.modes[1], 3920.0f * j, 0.0075f, 0.24f);
    configureMode(knock.modes[2], 5740.0f * j, 0.0050f, 0.16f);
    configureMode(knock.modes[3], 280.0f * j, 0.040f, 0.20f);
    knock.noise_amp = 0.42f;
    knock.noise_decay = std::exp(-1.0f / (0.0020f * kSampleRate));
    knock.noise_alpha = 0.55f;
    knock.remaining_samples = static_cast<int>(0.08f * kSampleRate);
    spawnVoice(knock);
}

void SoundEngine::playCounterReturn(float worldX)
{
    ModalVoice retreat;
    computePan(worldX, retreat.pan_l, retreat.pan_r);
    retreat.mode_count = 4;
    configureMode(retreat.modes[0], 160.0f, 0.052f, 0.22f);
    configureMode(retreat.modes[1], 380.0f, 0.032f, 0.14f);
    configureMode(retreat.modes[2], 2050.0f, 0.009f, 0.14f);
    configureMode(retreat.modes[3], 3520.0f, 0.006f, 0.09f);
    retreat.noise_amp = 0.24f;
    retreat.noise_decay = std::exp(-1.0f / (0.0022f * kSampleRate));
    retreat.noise_alpha = 0.40f;
    retreat.remaining_samples = static_cast<int>(0.09f * kSampleRate);
    spawnVoice(retreat);
}

void SoundEngine::playBlocked(float worldX)
{
    ModalVoice v;
    computePan(worldX, v.pan_l, v.pan_r);
    v.mode_count = 3;
    configureMode(v.modes[0], 132.0f, 0.042f, 0.20f);
    configureMode(v.modes[1], 225.0f, 0.028f, 0.12f);
    configureMode(v.modes[2], 380.0f, 0.015f, 0.06f);
    v.noise_amp = 0.10f;
    v.noise_decay = std::exp(-1.0f / (0.0032f * kSampleRate));
    v.noise_alpha = 0.16f;
    v.remaining_samples = static_cast<int>(0.07f * kSampleRate);
    spawnVoice(v);
}

void SoundEngine::renderStereoInt16(std::int16_t *out, int frames)
{
    const float master = m_muted.load() ? 0.0f : m_volume.load();
    std::lock_guard<std::mutex> lock(m_mutex);

    for (int f = 0; f < frames; ++f) {
        float sumL = 0.0f;
        float sumR = 0.0f;

        for (auto &v : m_voices) {
            if (!v.active)
                continue;
            if (v.delay_samples > 0) {
                --v.delay_samples;
                continue;
            }

            float sample = 0.0f;
            for (int m = 0; m < v.mode_count; ++m) {
                Mode &mode = v.modes[static_cast<std::size_t>(m)];
                const float next_re = mode.re * mode.rot_re - mode.im * mode.rot_im;
                const float next_im = mode.re * mode.rot_im + mode.im * mode.rot_re;
                mode.re = next_re;
                mode.im = next_im;
                sample += next_re * mode.gain;
            }

            if (v.noise_amp > 0.0002f) {
                const float w = next_noise(m_noiseState);
                v.noise_lp += v.noise_alpha * (w - v.noise_lp);
                const float hp = v.noise_lp - v.noise_hp_prev;
                v.noise_hp_prev = v.noise_lp * v.noise_highpass;
                sample += hp * v.noise_amp;
                v.noise_amp *= v.noise_decay;
            }

            sumL += sample * v.pan_l;
            sumR += sample * v.pan_r;

            if (--v.remaining_samples <= 0)
                v.active = false;
        }

        for (auto &p : m_plucks) {
            if (!p.active)
                continue;
            if (p.delay_samples > 0) {
                --p.delay_samples;
                continue;
            }

            const float cur = p.buf[static_cast<std::size_t>(p.pos)];
            // Low-pass string damping + fractional-delay interpolation for accurate tuning.
            const float damped = ((1.0f - p.damp) * cur + p.damp * p.prev) * p.decay;
            p.prev = cur;
            const float delayed = (1.0f - p.frac) * damped + p.frac * p.frac_state;
            p.frac_state = damped;
            p.buf[static_cast<std::size_t>(p.pos)] = delayed;
            if (++p.pos >= p.length)
                p.pos = 0;

            float env = 1.0f;
            if (p.elapsed_samples < p.attack_samples)
                env = static_cast<float>(p.elapsed_samples) / static_cast<float>(p.attack_samples);
            ++p.elapsed_samples;

            const float s = cur * p.gain * env;
            sumL += s * p.pan_l;
            sumR += s * p.pan_r;

            if (--p.remaining_samples <= 0)
                p.active = false;
        }

        const Stereo music = m_score ? m_score->nextFrame() : Stereo{};
        const float outL = std::tanh(sumL * master * 1.25f + music.left);
        const float outR = std::tanh(sumR * master * 1.25f + music.right);
        out[2 * f] = static_cast<std::int16_t>(outL * 32000.0f);
        out[2 * f + 1] = static_cast<std::int16_t>(outR * 32000.0f);
    }
}

} // namespace ur::audio
