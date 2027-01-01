#include "dice_physics.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace ur::presentation {

namespace {

constexpr float kPi = 3.14159265358979323846f;

// C2-continuous quintic smootherstep (zero velocity AND zero acceleration at endpoints).
float smootherstep(float edge0, float edge1, float x)
{
    if (edge1 <= edge0)
        return x >= edge1 ? 1.0f : 0.0f;
    const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
}

QVector3D lerp_vec(const QVector3D &a, const QVector3D &b, float t)
{
    return a + (b - a) * t;
}

float lerp_f(float a, float b, float t)
{
    return a + (b - a) * t;
}

} // namespace

DiceThrowSimulation::DiceThrowSimulation()
{
    prepare_throw(ur::DiceRoll::from_pattern(0b0101), 1928, ur::Side::lower);
}

QQuaternion DiceThrowSimulation::resting_orientation(bool marked, float yaw_deg, int variant)
{
    // Matches Die.glb geometry: vertex 0 (+Y) is marked; rotating by X=109.47122, Y=-120
    // puts an unmarked dark vertex straight up on +Y while resting flat on a face.
    const QQuaternion yaw = QQuaternion::fromAxisAndAngle(0.0f, 1.0f, 0.0f, yaw_deg);
    if (marked) {
        const float sym = static_cast<float>((variant % 3) * 120);
        return yaw * QQuaternion::fromAxisAndAngle(0.0f, 1.0f, 0.0f, sym);
    }
    const QQuaternion flip_x = QQuaternion::fromAxisAndAngle(1.0f, 0.0f, 0.0f, 109.47122f);
    const QQuaternion twist_y = QQuaternion::fromAxisAndAngle(0.0f, 1.0f, 0.0f, -120.0f);
    return yaw * flip_x * twist_y;
}

void DiceThrowSimulation::prepare_throw(ur::DiceRoll roll, std::uint64_t variation_seed,
                                        ur::Side roller, int dice_count)
{
    m_diceCount = std::clamp(dice_count, 1, 4);
    std::mt19937_64 rng(variation_seed
                        ^ (static_cast<std::uint64_t>(roll.pattern()) * 0x9e3779b97f4a7c15ull));
    std::uniform_real_distribution<float> u_yaw(-180.0f, 180.0f);
    std::uniform_real_distribution<float> u_xjit(-5.0f, 5.0f);
    std::uniform_real_distribution<float> u_zjit(-4.5f, 4.5f);
    // Deliberate stone-weight tumbling speed (~1.3 to 2.0 full revolutions) so tips read naturally.
    std::uniform_real_distribution<float> u_spin(440.0f, 700.0f);
    std::uniform_real_distribution<float> u_axis(-1.0f, 1.0f);

    // Clean landing pockets on each player's side of the inlaid bridge,
    // between their reserve (-X) and finished stacks (+X), ordered left-to-right from their seat.
    m_roller = roller;
    m_sideSign = (roller == ur::Side::lower) ? 1.0f : -1.0f;
    m_throwDir = m_sideSign;

    const std::array<QVector3D, 4> lower_slots_4 = {
        QVector3D(-31.0f, kDieRestingY, 102.0f),
        QVector3D(-2.0f, kDieRestingY, 108.0f),
        QVector3D(27.0f, kDieRestingY, 94.0f),
        QVector3D(56.0f, kDieRestingY, 102.0f),
    };
    const std::array<QVector3D, 4> upper_slots_4 = {
        QVector3D(56.0f, kDieRestingY, -102.0f),
        QVector3D(27.0f, kDieRestingY, -94.0f),
        QVector3D(-2.0f, kDieRestingY, -108.0f),
        QVector3D(-31.0f, kDieRestingY, -102.0f),
    };
    const std::array<QVector3D, 4> lower_slots_3 = {
        QVector3D(-22.0f, kDieRestingY, 104.0f),
        QVector3D(12.0f, kDieRestingY, 95.0f),
        QVector3D(46.0f, kDieRestingY, 104.0f),
        QVector3D(46.0f, kDieRestingY, 104.0f),
    };
    const std::array<QVector3D, 4> upper_slots_3 = {
        QVector3D(46.0f, kDieRestingY, -104.0f),
        QVector3D(12.0f, kDieRestingY, -95.0f),
        QVector3D(-22.0f, kDieRestingY, -104.0f),
        QVector3D(-22.0f, kDieRestingY, -104.0f),
    };
    const auto &base_slots = (m_diceCount == 3)
        ? ((roller == ur::Side::lower) ? lower_slots_3 : upper_slots_3)
        : ((roller == ur::Side::lower) ? lower_slots_4 : upper_slots_4);
    // Release the dice from one cupped hand on the roller's near-left edge,
    // fanning cleanly through the open corridor between reserve and finished stacks.
    const float hand_origin_x = (roller == ur::Side::lower) ? -42.0f : 66.0f;

    QVector3D sum_start(0, 0, 0), sum_mid(0, 0, 0), sum_end(0, 0, 0);

    for (std::size_t i = 0; i < 4; ++i) {
        DieTrack &tr = m_tracks[i];
        tr.marked = roll.dice[i];

        const float fx = base_slots[i].x() + u_xjit(rng);
        const float abs_fz = std::clamp(std::abs(base_slots[i].z()) + u_zjit(rng), 84.0f, 116.0f);
        const float fz = m_sideSign * abs_fz;
        tr.end_pos = QVector3D(fx, kDieRestingY, fz);

        const float start_x = hand_origin_x + m_throwDir * (static_cast<float>(i) * 8.5f)
            + u_xjit(rng) * 0.6f;
        const float travel_x = fx - start_x;
        const float travel_z = m_sideSign * (94.0f + static_cast<float>(i % 2) * 6.0f + u_zjit(rng));

        tr.start_pos = QVector3D(start_x, 88.0f + static_cast<float>(i) * 7.0f, fz + travel_z);
        tr.bounce1_pos = QVector3D(fx - travel_x * 0.44f, kDieRestingY, fz + travel_z * 0.44f);
        tr.bounce2_pos = QVector3D(fx - travel_x * 0.14f, kDieRestingY, fz + travel_z * 0.13f);

        tr.toss_arc_y = 24.0f + static_cast<float>(i % 2) * 6.0f;
        tr.peak2_y = 24.0f + std::abs(u_xjit(rng)) * 1.2f;
        tr.peak3_y = 8.0f + std::abs(u_zjit(rng)) * 0.6f;

        QVector3D axis(u_axis(rng), u_axis(rng) * 0.55f, u_axis(rng));
        if (axis.lengthSquared() < 0.05f)
            axis = QVector3D(0.9f, 0.35f, 0.65f);
        tr.spin_axis = axis.normalized();

        // Horizontal rocking axis perpendicular to travel for realistic tetrahedral tip-settle.
        QVector3D rock(-travel_z, 0.0f, -travel_x);
        if (rock.lengthSquared() < 0.01f)
            rock = QVector3D(1.0f, 0.0f, 0.0f);
        tr.rock_axis = rock.normalized();
        tr.total_spin_deg = u_spin(rng);

        tr.target_rot = resting_orientation(tr.marked, u_yaw(rng), static_cast<int>(i));

        if (static_cast<int>(i) < m_diceCount) {
            sum_start += tr.start_pos;
            sum_mid += tr.bounce1_pos;
            sum_end += tr.end_pos;
        }
    }

    // Vary the rhythm after generating the poses so saved throws keep their resting spots.
    std::uniform_real_distribution<float> jitter(-0.014f, 0.014f);
    const float stagger = jitter(rng);
    for (std::size_t i = 0; i < m_tracks.size(); ++i) {
        auto &tr = m_tracks[i];
        const float order = static_cast<float>(i);
        tr.t_launch = order * (0.048f + stagger);
        tr.t_bounce1 = 0.28f + order * (0.038f + 0.6f * stagger) + jitter(rng);
        tr.t_bounce2 = 0.53f + order * 0.035f + jitter(rng);
        tr.t_settle = 0.73f + order * 0.034f + jitter(rng);
        tr.t_rock_end = std::min(0.99f, tr.t_settle + 0.15f);
    }

    // Occasionally bring the inner stones together on the second impact, then fan out.
    m_clink = (m_diceCount >= 3) && std::bernoulli_distribution(0.28)(rng);
    if (m_clink) {
        auto &a = m_tracks[1];
        auto &b = m_tracks[2];
        const auto centre = (a.bounce2_pos + b.bounce2_pos) * 0.5f;
        const QVector3D offset(7.8f * m_throwDir, 0, 0);
        a.bounce2_pos = centre - offset;
        b.bounce2_pos = centre + offset;
        a.t_bounce2 = b.t_bounce2 = (a.t_bounce2 + b.t_bounce2) * 0.5f;
    }
    for (auto &tr : m_tracks) {
        tr.t_extra = 0;
        if (std::bernoulli_distribution(0.12)(rng)) {
            tr.t_extra = std::lerp(tr.t_bounce2, tr.t_settle, 0.68f);
            tr.peak3_y *= 0.58f;
        }
    }

    const float invCount = 1.0f / static_cast<float>(m_diceCount);
    m_startCluster = sum_start * invCount;
    m_midCluster = sum_mid * invCount;
    m_endCluster = sum_end * invCount;
}

void DiceThrowSimulation::prepare_camera(const QVector3D &user_pos, const QVector3D &user_target,
                                         float user_fov)
{
    m_userCamPos = user_pos;
    m_userCamTarget = user_target;
    m_userCamFov = user_fov;
}

std::array<DiePose, 4> DiceThrowSimulation::sample(float t) const
{
    std::array<DiePose, 4> poses{};
    const float clamped = std::clamp(t, 0.0f, 1.0f);

    for (std::size_t i = 0; i < 4; ++i) {
        const DieTrack &tr = m_tracks[i];
        DiePose pose;
        pose.marked = tr.marked;

        if (clamped >= tr.t_rock_end) {
            pose.position = tr.end_pos;
            pose.rotation = tr.target_rot;
            poses[i] = pose;
            continue;
        }

        if (clamped >= tr.t_settle) {
            // Tetrahedral edge-rocking settle: the stone tips gently onto its flat base face.
            const float u = std::clamp((clamped - tr.t_settle)
                                           / std::max(0.001f, tr.t_rock_end - tr.t_settle),
                                       0.0f, 1.0f);
            const float rock_deg = std::sin(u * 2.5f * kPi) * std::exp(-4.0f * u) * 15.0f;
            const float lift = std::abs(std::sin(u * 2.5f * kPi)) * std::exp(-4.5f * u) * 1.4f;
            pose.position = tr.end_pos + QVector3D(0.0f, lift, 0.0f);
            pose.rotation = QQuaternion::fromAxisAndAngle(tr.rock_axis, rock_deg) * tr.target_rot;
            poses[i] = pose;
            continue;
        }

        const float local_t = std::max(0.0f, clamped - tr.t_launch);
        const float b1 = tr.t_bounce1 - tr.t_launch;
        const float b2 = tr.t_bounce2 - tr.t_launch;
        const float b3 = tr.t_settle - tr.t_launch;

        QVector3D pos;
        if (local_t < b1) {
            // Lofted toss dropping with true gravity acceleration onto bounce 1.
            const float u = std::clamp(local_t / std::max(0.001f, b1), 0.0f, 1.0f);
            pos = lerp_vec(tr.start_pos, tr.bounce1_pos, u);
            const float y_grav = tr.start_pos.y() * (1.0f - u * u) + kDieRestingY * (u * u);
            const float loft = tr.toss_arc_y * 4.0f * u * (1.0f - u) * (1.0f - 0.55f * u);
            pos.setY(std::max(kDieRestingY, y_grav + loft));
        } else if (local_t < b2) {
            // Heavy stone first rebound parabola.
            const float u = std::clamp((local_t - b1) / std::max(0.001f, b2 - b1), 0.0f, 1.0f);
            // Decelerating horizontal glide across the wood.
            const float hu = 1.0f - (1.0f - u) * (1.0f - u * 0.25f);
            pos = lerp_vec(tr.bounce1_pos, tr.bounce2_pos, hu);
            pos.setY(kDieRestingY + tr.peak2_y * 4.0f * u * (1.0f - u));
        } else {
            // Final low hop & friction skid into resting spot.
            const float u = std::clamp((local_t - b2) / std::max(0.001f, b3 - b2), 0.0f, 1.0f);
            const float skid = 1.0f - (1.0f - u) * (1.0f - u);
            pos = lerp_vec(tr.bounce2_pos, tr.end_pos, skid);
            float phase = u;
            float peak = tr.peak3_y;
            if (tr.t_extra > 0) {
                if (clamped < tr.t_extra) {
                    phase = (clamped - tr.t_bounce2) / (tr.t_extra - tr.t_bounce2);
                } else {
                    phase = (clamped - tr.t_extra) / (tr.t_settle - tr.t_extra);
                    peak *= 0.22f;
                }
            }
            pos.setY(kDieRestingY + peak * 4.0f * phase * (1.0f - phase));
        }

        // Smooth cubic angular velocity decay landing right into the rocking settle phase.
        const float progress = std::clamp(local_t / std::max(0.001f, b3), 0.0f, 1.0f);
        const float rem = 1.0f - progress;
        const float angle_left = tr.total_spin_deg * rem * rem * (0.4f + 0.6f * rem);
        pose.position = pos;
        pose.rotation = QQuaternion::fromAxisAndAngle(tr.spin_axis, angle_left) * tr.target_rot;
        poses[i] = pose;
    }

    return poses;
}

std::array<DiePose, 4> DiceThrowSimulation::resting_poses() const
{
    return sample(1.0f);
}

QVector3D DiceThrowSimulation::cluster_center(float t) const
{
    const auto poses = sample(t);
    QVector3D sum(0.0f, 0.0f, 0.0f);
    for (int i = 0; i < m_diceCount; ++i)
        sum += poses[static_cast<std::size_t>(i)].position;
    return sum / static_cast<float>(m_diceCount);
}

CameraShotFrame DiceThrowSimulation::sample_camera(float s) const
{
    const float u = std::clamp(s, 0.0f, 1.0f);

    // Golf-tournament green-side jib / Steadicam orbit:
    // Parameterize BOTH user camera and hero shot in spherical orbit coordinates
    // (yaw, pitch, radius, focus, fov) and blend with ONE continuous C2 envelope!
    // Zero mid-shot stops, zero piecewise kinks — one fluid sweeping curved orbit.
    const QVector3D userOffset = m_userCamPos - m_userCamTarget;
    const float userDist = std::max(60.0f, userOffset.length());
    const float userPitch = std::atan2(userOffset.y(), std::hypot(userOffset.x(), userOffset.z()))
        * (180.0f / kPi);
    const float userYaw = std::atan2(userOffset.x(), userOffset.z()) * (180.0f / kPi);

    // Single C2 bell envelope: silky ease-in (0 -> 0.24), full hero orbit (0.24 -> 0.84),
    // silky ease-out back to exact user camera (0.84 -> 1.00).
    const float envIn = smootherstep(0.00f, 0.24f, u);
    const float envOut = 1.0f - smootherstep(0.82f, 1.00f, u);
    const float env = envIn * envOut;

    // Continuous unbroken sweeping orbit around the tumbling dice (~52 deg curved jib arc).
    // Uses a smooth decelerating power curve so the sweep glides boldly through the bounces
    // and slows naturally into a gentle breathing drift while reading the settled tips.
    const float orbitProg = 1.0f - std::pow(1.0f - u, 2.15f);
    // Keep the close-up on the viewer's side, including when they orbit manually.
    // Pick a single heading for the entire arc so it stays continuous across +/-180.
    const float viewerSign = (userOffset.z() >= 0.0f) ? 1.0f : -1.0f;
    const bool acrossBoard = (viewerSign * m_sideSign) < 0.0f;
    const float sweepSign = viewerSign * m_throwDir;
    const float yawStart = -sweepSign * 30.0f;
    const float yawEnd = sweepSign * 22.0f;
    const float heading = (viewerSign < 0.0f) ? std::copysign(180.0f, userYaw) : 0.0f;
    const float heroYaw = heading + lerp_f(yawStart, yawEnd, orbitProg);
    const float yawDeg = lerp_f(userYaw, heroYaw, env);

    // From the opposite seat the camera needs to see over the raised board rim.
    // From an overhead view, keep the swoop gentler so the dive is not jarring.
    const float craneCurve = smootherstep(0.20f, 0.76f, u);
    const float overheadBlend = smootherstep(55.0f, 84.0f, userPitch);
    const float sameSidePitch = lerp_f(lerp_f(11.0f, 42.0f, overheadBlend),
                                       lerp_f(40.0f, 57.0f, overheadBlend), craneCurve);
    const float heroPitch = acrossBoard ? lerp_f(50.0f, 57.0f, craneCurve) : sameSidePitch;
    const float pitchDeg = lerp_f(userPitch, heroPitch, env);

    // Gentle telephoto push-in during the orbit (188 mm -> 146 mm).
    const float heroDist = lerp_f(188.0f, 146.0f, smootherstep(0.10f, 0.78f, u));
    const float dist = lerp_f(userDist, heroDist, env);

    // Smooth single-arc focal target gliding from bounce zone to exact settled cluster center.
    const QVector3D focusStart(m_midCluster.x(), 14.0f, m_midCluster.z() - 8.0f * m_sideSign);
    const QVector3D focusEnd(m_endCluster.x() + 2.0f * m_sideSign, 7.0f,
                             m_endCluster.z() - 2.0f * m_sideSign);
    const QVector3D heroFocus = lerp_vec(focusStart, focusEnd, smootherstep(0.08f, 0.68f, u));
    const QVector3D focus = lerp_vec(m_userCamTarget, heroFocus, env);

    // Subtle broadcast telephoto lens compression (38 deg -> 31 deg -> 38 deg).
    const float heroFov = lerp_f(30.5f, 33.5f, craneCurve);
    const float fov = lerp_f(m_userCamFov, heroFov, env);

    const float yawRad = yawDeg * (kPi / 180.0f);
    const float pitchRad = pitchDeg * (kPi / 180.0f);
    const float horiz = dist * std::cos(pitchRad);

    CameraShotFrame out;
    out.target = focus;
    out.position = QVector3D(
        focus.x() + horiz * std::sin(yawRad),
        std::max(14.0f, focus.y() + dist * std::sin(pitchRad)),
        focus.z() + horiz * std::cos(yawRad));
    out.fov = fov;
    return out;
}

std::vector<DieImpactEvent> DiceThrowSimulation::impact_events() const
{
    std::vector<DieImpactEvent> events;
    events.reserve(24);

    // Subtle pitch differentiation across the four individual hand-carved stones.
    constexpr std::array<float, 4> kStonePitch = {0.95f, 1.02f, 0.98f, 1.06f};

    for (int i = 0; i < m_diceCount; ++i) {
        const DieTrack &tr = m_tracks[static_cast<std::size_t>(i)];
        const float pitch = kStonePitch[static_cast<std::size_t>(i)];

        // Bounce 1: primary heavy wooden tabletop impact.
        events.push_back(DieImpactEvent{
            tr.t_bounce1, i, 0.88f - static_cast<float>(i) * 0.04f, tr.bounce1_pos.x(), pitch, false, false});
        // Bounce 2: softer second stone hop.
        events.push_back(DieImpactEvent{
            tr.t_bounce2, i, 0.48f - static_cast<float>(i) * 0.02f, tr.bounce2_pos.x(), pitch, false, false});
        if (tr.t_extra > 0) {
            const float x = sample(tr.t_extra)[static_cast<std::size_t>(i)].position.x();
            events.push_back({tr.t_extra, i, 0.27f, x, pitch, false, false});
        }
        // Final landing into resting position.
        events.push_back(DieImpactEvent{
            tr.t_settle, i, tr.t_extra > 0 ? 0.17f : 0.27f, tr.end_pos.x(), pitch, false, false});
        // Two gentle tetrahedral edge-rocking settle micro-taps as the stone tips flat!
        const float rockDur = tr.t_rock_end - tr.t_settle;
        events.push_back(DieImpactEvent{
            tr.t_settle + rockDur * 0.4f, i, 0.14f, tr.end_pos.x(), pitch * 1.04f, true, false});
        events.push_back(DieImpactEvent{
            tr.t_settle + rockDur * 0.8f, i, 0.07f, tr.end_pos.x(), pitch * 1.08f, true, false});
    }

    if (m_clink) {
        const float x = (m_tracks[1].bounce2_pos.x() + m_tracks[2].bounce2_pos.x()) * 0.5f;
        events.push_back({m_tracks[1].t_bounce2, 1, 0.34f, x, 1.0f, false, true});
    }

    std::sort(events.begin(), events.end(),
              [](const DieImpactEvent &a, const DieImpactEvent &b) {
                  return a.physics_t < b.physics_t;
              });
    return events;
}

} // namespace ur::presentation
