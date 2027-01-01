#pragma once

#include <QVector3D>
#include <optional>
#include <vector>

namespace ur::presentation {

struct CounterPose {
    QVector3D position;
    QVector3D rotation;
    float scaleY{1};
    float groundY{0};
};

// A track starts at the piece's base and visits each route centre in order.
// Positions are in board millimetres, times in milliseconds.
class CounterMotion {
public:
    struct Stop {
        QVector3D position;
        bool occupied{false};
    };

    CounterMotion(std::vector<Stop> route, float initialLift, std::optional<QVector3D> reserve,
                  bool fast);

    CounterPose mover(float ms) const;
    CounterPose captured(float ms) const;
    QVector3D impulse(float ms) const;
    float contactMs() const { return m_contact; }
    float arrivalMs() const { return m_contact + (m_reserve ? pause + followThrough : 0); }
    float returnMs() const { return m_contact + pause + flight; }
    float durationMs() const { return (m_reserve ? returnMs() : arrivalMs()) + settle; }

private:
    static constexpr float lift = 115, pause = 90, followThrough = 180, flight = 560, settle = 95;
    std::vector<Stop> m_route;
    float m_initialLift;
    std::optional<QVector3D> m_reserve;
    bool m_fast;
    float m_contact{lift};
    QVector3D m_direction;
};

} // namespace ur::presentation
