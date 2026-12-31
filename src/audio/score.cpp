#include "score.h"

#include <cmath>
#include <utility>

namespace ur::audio {

Score::Score(Bank clips) : m_clips(std::move(clips)) {}

void Score::request(Cue cue)
{
    if (cue <= Cue::Victory)
        m_target = cue;
}

void Score::cast()
{
    // Skipping a throw or clicking twice mustn't truncate a ringing pluck.
    if (m_castFrame < 0)
        m_castFrame = 0;
}

void Score::setVolume(float volume)
{
    m_goal = std::clamp(volume, 0.0f, 1.0f);
}

Stereo Score::sample(Cue cue, int frame) const
{
    const Clip &pcm = clip(cue);
    const auto i = static_cast<std::size_t>(frame) * 2;
    if (i + 1 >= pcm.size())
        return {};
    return {pcm[i] / 32768.f, pcm[i + 1] / 32768.f};
}

Stereo Score::nextFrame()
{
    // The final strike follows the winning move immediately. Let the coda
    // pass back to the title, even if the player stays on the results screen.
    const bool ending = m_current == Cue::Victory;
    const int end = static_cast<int>(clip(Cue::Victory).size() / 2);
    if (ending && m_target == Cue::Victory && m_frame >= end - beat)
        m_target = Cue::Courtyard;

    if (m_current != m_target && m_fade == 0 &&
        (ending || m_target == Cue::Victory || m_frame % beat == 0)) {
        m_from = m_current;
        m_fromFrame = m_frame;
        m_current = m_target;
        if (ending || m_current == Cue::Victory)
            m_frame = 0;
        else
            m_frame %= loopFrames(m_current);
        m_fadeLength = m_current == Cue::Victory ? rate / 8 : beat;
        m_fade = m_fadeLength;
    }

    Stereo result = sample(m_current, m_frame);
    if (m_fade) {
        const Stereo old = sample(m_from, m_fromFrame);
        const float theta = 1.57079633f * (1.f - float(m_fade) / m_fadeLength);
        const float a = std::cos(theta), b = std::sin(theta);
        result = {a * old.left + b * result.left, a * old.right + b * result.right};
        if (++m_fromFrame == loopFrames(m_from) && m_from != Cue::Victory)
            m_fromFrame = 0;
        --m_fade;
    }
    if (++m_frame == loopFrames(m_current) && m_current != Cue::Victory)
        m_frame = 0;

    if (m_castFrame >= 0) {
        const Stereo flourish = sample(Cue::Cast, m_castFrame);
        result.left += flourish.left;
        result.right += flourish.right;
        if (++m_castFrame >= static_cast<int>(clip(Cue::Cast).size() / 2))
            m_castFrame = -1;
    }
    const float step = 1.f / (rate * 0.045f);
    m_volume += std::clamp(m_goal - m_volume, -step, step);
    return {result.left * m_volume, result.right * m_volume};
}
} // namespace ur::audio
