#pragma once

#include "rules.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace ur::audio {

// The four repeating cues share a pulse and a two-bar phrase length.
enum class Cue { Courtyard, Opening, Crossing, Homeward, Victory, Cast, Count };

inline Cue matchCue(const Position &position)
{
    if (position.phase == Phase::Finished)
        return Cue::Victory;
    const int leading = std::max(position.finished[0], position.finished[1]);
    if (leading >= 5)
        return Cue::Homeward;
    if (leading >= 1 || position.turn_number >= 14)
        return Cue::Crossing;
    return Cue::Opening;
}

struct Stereo {
    float left = 0, right = 0;
};

// All playback state is owned by the audio callback. Pass commands under
// SoundEngine's existing lock. No allocations or I/O while mixing.
class Score {
public:
    static constexpr int rate = 48000;
    static constexpr int beat = rate * 3 / 4;
    static constexpr int bar = beat * 4;
    static constexpr int cycle = bar * 8;
    static constexpr int loopFrames(Cue cue) { return cue == Cue::Homeward ? bar * 6 : cycle; }
    using Clip = std::vector<std::int16_t>;
    using Bank = std::array<Clip, static_cast<int>(Cue::Count)>;

    explicit Score(Bank clips);
    void request(Cue next);
    void cast();
    void setVolume(float volume);
    Stereo nextFrame();
    Cue current() const { return m_current; }

private:
    const Clip &clip(Cue cue) const { return m_clips[static_cast<int>(cue)]; }
    Stereo sample(Cue cue, int frame) const;
    Bank m_clips;
    Cue m_current = Cue::Courtyard;
    Cue m_target = Cue::Courtyard;
    Cue m_from = Cue::Courtyard;
    int m_frame = 0;
    int m_fromFrame = 0;
    int m_fade = 0;
    int m_fadeLength = 0;
    int m_castFrame = -1;
    float m_volume = 0;
    float m_goal = 0.45f;
};
} // namespace ur::audio
