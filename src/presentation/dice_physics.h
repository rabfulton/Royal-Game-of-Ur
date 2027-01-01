#pragma once

#include "rules.h"

#include <QQuaternion>
#include <QVector3D>
#include <array>
#include <cstdint>
#include <vector>

namespace ur::presentation {

constexpr float kDieRestingY = 3.87836f;

struct DiePose {
    QVector3D position{};
    QQuaternion rotation{};
    bool marked{false};
};

struct DieImpactEvent {
    float physics_t{0.0f};
    int die_index{0};
    float intensity{0.5f};
    float world_x{0.0f};
    float pitch_scale{1.0f};
    bool is_rock{false};
    bool is_clink{false};
};

struct CameraShotFrame {
    QVector3D position{};
    QVector3D target{};
    float fov{38.0f};
};

// Generates weighty multi-bounce tetrahedral dice trajectories covering all 16
// patterns plus a smooth, motion-control 3-act cinematic camera curve.
class DiceThrowSimulation {
public:
    DiceThrowSimulation();

    // Configure a new throw whose result is already fixed in `roll`.
    void prepare_throw(ur::DiceRoll roll, std::uint64_t variation_seed,
                       ur::Side roller, int dice_count = 4);

    // Anchor the cinematic camera's start/return pose to the player's exact current camera.
    void prepare_camera(const QVector3D &user_pos, const QVector3D &user_target, float user_fov);

    // Die poses at normalized physics time t in [0, 1].
    std::array<DiePose, 4> sample(float t) const;

    // Immediate resting poses (identical to sample(1.0f)).
    std::array<DiePose, 4> resting_poses() const;

    // Smoothed dice centroid (useful for non-cinematic focus too).
    QVector3D cluster_center(float t) const;

    // Full 3-act cinema camera pose at normalized shot time s in [0, 1].
    CameraShotFrame sample_camera(float s) const;

    // Exact time-sorted tabletop bounce, rock-settle, and stone-clink events for audio sync.
    std::vector<DieImpactEvent> impact_events() const;

    ur::Side roller() const { return m_roller; }

private:
    struct DieTrack {
        QVector3D start_pos{};
        QVector3D bounce1_pos{};
        QVector3D bounce2_pos{};
        QVector3D end_pos{};
        float toss_arc_y{22.0f};
        float peak2_y{23.0f};
        float peak3_y{7.8f};
        float t_launch{0.0f};
        float t_bounce1{0.34f};
        float t_bounce2{0.62f};
        float t_extra{0}; // Optional last small rebound before settling.
        float t_settle{0.84f};
        float t_rock_end{0.96f};
        QVector3D spin_axis{1.0f, 0.3f, 0.5f};
        QVector3D rock_axis{1.0f, 0.0f, 0.0f};
        float total_spin_deg{620.0f};
        QQuaternion target_rot{};
        bool marked{false};
    };

    static QQuaternion resting_orientation(bool marked, float yaw_deg, int variant);

    std::array<DieTrack, 4> m_tracks{};
    QVector3D m_userCamPos{18.0f, 255.0f, 250.0f};
    QVector3D m_userCamTarget{2.0f, 10.0f, 12.0f};
    float m_userCamFov{38.0f};
    QVector3D m_startCluster{};
    QVector3D m_midCluster{};
    QVector3D m_endCluster{};
    ur::Side m_roller{ur::Side::lower};
    int m_diceCount{4};
    bool m_clink{false};
    float m_sideSign{1.0f};
    float m_throwDir{1.0f};
};

} // namespace ur::presentation
