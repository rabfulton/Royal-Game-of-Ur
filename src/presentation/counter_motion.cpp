#include "counter_motion.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <numbers>
#include <utility>

namespace ur::presentation {
namespace {

constexpr float pi = std::numbers::pi_v<float>;
constexpr float diameter = 21.4f;

float smooth(float t)
{
    return t * t * (3 - 2 * t);
}

float travelTime(const QVector3D &from, const QVector3D &to)
{
    return from.y() == to.y() ? 185 : 250;
}

CounterPose resting(const QVector3D &at, float compression = 0)
{
    return {at, {}, 1 - 0.12f * compression, at.y()};
}

} // namespace

CounterMotion::CounterMotion(std::vector<Stop> route, float initialLift,
                             std::optional<QVector3D> reserve, bool fast)
    : m_route(std::move(route)), m_initialLift(initialLift), m_reserve(reserve), m_fast(fast)
{
    assert(m_route.size() >= 2);
    for (size_t i = 1; i < m_route.size(); ++i)
        m_contact += travelTime(m_route[i - 1].position, m_route[i].position);
    m_direction = (m_route.back().position - m_route[m_route.size() - 2].position).normalized();
}

CounterPose CounterMotion::mover(float ms) const
{
    const auto &start = m_route.front().position;
    const auto &end = m_route.back().position;
    if (ms < lift) {
        auto pose = resting(start);
        pose.position.setY(start.y() + std::lerp(m_initialLift, 6.0f, smooth(ms / lift)));
        return pose;
    }
    if (ms >= arrivalMs()) {
        const float u = std::min(1.0f, (ms - arrivalMs()) / settle);
        return resting(end, std::sin(pi * u));
    }

    // Stop rim to rim at contact. Only advance onto the plaque as the victim lifts away.
    const auto rim = end - diameter * m_direction;
    const float clearance = m_route[m_route.size() - 2].occupied ? 6.0f : 0.0f;
    if (ms >= m_contact) {
        const float u = std::max(0.0f, (ms - m_contact - pause) / followThrough);
        auto pose = resting(rim + (end - rim) * smooth(u));
        pose.position.setY(end.y() + clearance * (1 - u) + 3 * std::sin(pi * u));
        return pose;
    }

    float remaining = ms - lift;
    for (size_t i = 1; i < m_route.size(); ++i) {
        const auto &a = m_route[i - 1];
        const auto &b = m_route[i];
        const float duration = travelTime(a.position, b.position);
        const bool last = i + 1 == m_route.size();
        if (remaining >= duration && !last) {
            remaining -= duration;
            continue;
        }
        const float u = std::min(1.0f, remaining / duration);
        const bool tray = a.position.y() != b.position.y();
        const bool slide = m_fast && !tray;
        const float t = slide ? u : smooth(u);
        const QVector3D target = last && m_reserve ? rim : b.position;
        const QVector3D delta = target - a.position;
        CounterPose pose;
        pose.position = a.position + delta * t;
        pose.groundY = t < 0.5f ? a.position.y() : b.position.y();

        // Keep clear of counters already on intermediate squares and of the board edge.
        const float fromLift = i == 1 || a.occupied || m_fast ? 6 : 0;
        const float toLift = last ? (m_reserve ? clearance : 0) : (b.occupied || m_fast ? 6 : 0);
        const float arc = 4 * u * (1 - u);
        const float hop = tray ? 25 : (slide ? 0 : 7);
        // In a fast slide, start descending only once the trailing rim clears the last disc.
        const float descent = slide ? smooth(std::max(0.0f, (t - 0.65f) / 0.35f)) : t;
        pose.position.setY(pose.position.y() + std::lerp(fromLift, toLift, descent) + hop * arc);
        const auto dir = QVector3D(delta.x(), 0, delta.z()).normalized();
        pose.rotation = QVector3D(dir.z(), 0, -dir.x()) * (slide ? 0 : 3 * arc);
        return pose;
    }
    return resting(end);
}

CounterPose CounterMotion::captured(float ms) const
{
    assert(m_reserve);
    const auto &at = m_route.back().position;
    const float t = (ms - m_contact - pause) / flight;
    if (t <= 0)
        return resting(at);
    if (t >= 1)
        return resting(*m_reserve, std::sin(pi * std::min(1.0f, (ms - returnMs()) / settle)));

    const float arc = 4 * t * (1 - t);
    const float recoil = std::sin(pi * std::min(t * 2, 1.0f));
    CounterPose pose;
    pose.position = at + (*m_reserve - at) * smooth(t) + m_direction * (18 * recoil);
    pose.position.setY(pose.position.y() + 36 * arc);
    pose.groundY = t < 0.5f ? at.y() : m_reserve->y();
    // A quarter turn leaves the five-dot pattern aligned at rest.
    pose.rotation = QVector3D(8 * recoil, 90 * smooth(t), -12 * arc);
    return pose;
}

QVector3D CounterMotion::impulse(float ms) const
{
    const float t = (ms - m_contact) / 200;
    if (!m_reserve || t <= 0 || t >= 1)
        return {};
    return m_direction * (1.4f * std::sin(4 * pi * t) * (1 - t) * (1 - t));
}

} // namespace ur::presentation
