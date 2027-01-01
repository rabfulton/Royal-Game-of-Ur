#include "dice_physics.h"
#include "match_controller.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QFile>
#include <QTemporaryDir>
#include <QTimer>
#include <cmath>
#include <iostream>

namespace {

int failures = 0;

void check(bool cond, const char *msg)
{
    if (!cond) {
        std::cerr << "FAIL: " << msg << '\n';
        ++failures;
    }
}

void test_dice_simulation_all_16_patterns()
{
    constexpr std::array<std::pair<float, float>, 7> kReserveOffsets = {{
        {-142.0f, 103.0f}, {-116.0f, 103.0f}, {-90.0f, 103.0f}, {-64.0f, 103.0f},
        {-129.0f, 126.0f}, {-103.0f, 126.0f}, {-77.0f, 126.0f},
    }};
    constexpr std::array<float, 3> kFinishX = {93.25f, 119.25f, 145.25f};

    ur::presentation::DiceThrowSimulation sim;
    for (auto side : {ur::Side::lower, ur::Side::upper}) {
        const float zSign = (side == ur::Side::lower) ? 1.0f : -1.0f;
        for (std::uint8_t pattern = 0; pattern < 16; ++pattern) {
            const auto roll = ur::DiceRoll::from_pattern(pattern);
            sim.prepare_throw(roll, 1000 + pattern, side);
            const auto rest = sim.resting_poses();
            const auto at_one = sim.sample(1.0f);

            for (std::size_t i = 0; i < 4; ++i) {
                check(rest[i].marked == roll.dice[i], "Die marked flag matches pattern");
                check(std::abs(rest[i].position.y() - ur::presentation::kDieRestingY) < 0.01f,
                      "Die rests flush on table");
                check(rest[i].position.z() * zSign > 65.0f,
                      "Die settles on the roller's side of the board");
                check((rest[i].position - at_one[i].position).length() < 0.001f,
                      "resting_poses matches sample(1.0)");
                // Ensure no overlap between any pair of dice at rest (edge=19mm -> circumradius ~11mm).
                for (std::size_t j = i + 1; j < 4; ++j) {
                    const float dist = (rest[i].position - rest[j].position).length();
                    check(dist > 17.5f, "Settled dice do not overlap");
                }
            }

            // Sample full throw trajectory to ensure dice stay clear of board, reserves and finished stacks.
            for (int step = 0; step <= 40; ++step) {
                const auto poses = sim.sample(static_cast<float>(step) / 40.0f);
                for (const auto &p : poses) {
                    const bool inBoardFootprint = std::abs(p.position.x()) < 160.0f
                        && std::abs(p.position.z()) < 65.0f && p.position.y() < 26.0f;
                    check(!inBoardFootprint, "Die trajectory stays clear of the board");
                    if (p.position.y() < 18.0f) {
                        for (const auto &[rx, rz] : kReserveOffsets) {
                            const float d = std::hypot(p.position.x() - rx, p.position.z() - rz * zSign);
                            check(d > 21.7f, "Die trajectory stays clear of reserve counters");
                        }
                        for (float fx : kFinishX) {
                            const float d = std::hypot(p.position.x() - fx, p.position.z() - 103.0f * zSign);
                            check(d > 21.7f, "Die trajectory stays clear of finished stacks");
                        }
                    }
                }
            }
        }
    }

    // Verify 3-act cinematic camera begins and ends smoothly at exact user anchor.
    sim.prepare_throw(ur::DiceRoll::from_pattern(0b0101), 1928, ur::Side::lower);
    const QVector3D userPos(32.0f, 255.0f, 255.0f);
    const QVector3D userTgt(2.0f, 10.0f, 12.0f);
    sim.prepare_camera(userPos, userTgt, 38.0f);
    const auto camStart = sim.sample_camera(0.0f);
    const auto camEnd = sim.sample_camera(1.0f);
    check((camStart.position - userPos).length() < 0.01f, "Cinematic shot starts at user camera");
    check((camEnd.position - userPos).length() < 0.01f, "Cinematic shot returns to exact user camera");
    check(std::abs(camStart.fov - 38.0f) < 0.01f && std::abs(camEnd.fov - 38.0f) < 0.01f,
          "Cinematic shot restores user FOV");
    auto prev = camStart;
    for (int step = 1; step <= 100; ++step) {
        const auto cur = sim.sample_camera(static_cast<float>(step) / 100.0f);
        check((cur.position - prev.position).length() < 42.0f, "Cinematic camera has no sudden jumps");
        prev = cur;
    }

    const auto impacts = sim.impact_events();
    check(impacts.size() >= 20, "Generates full bounce and edge-rocking audio impact schedule");
    for (std::size_t k = 1; k < impacts.size(); ++k) {
        check(impacts[k].physics_t >= impacts[k - 1].physics_t, "Impact events are sorted in time");
    }
}

void test_throw_variation()
{
    ur::presentation::DiceThrowSimulation sim;
    int clinks = 0;
    int extra = 0;
    float first = -1;
    bool varied = false;
    for (int seed = 0; seed < 128; ++seed) {
        const auto side = seed % 2 ? ur::Side::upper : ur::Side::lower;
        sim.prepare_throw(ur::DiceRoll::from_pattern(5), seed, side);
        const auto events = sim.impact_events();
        if (first < 0)
            first = events.front().physics_t;
        varied |= first != events.front().physics_t;
        int landings = 0;
        for (const auto &event : events) {
            const auto poses = sim.sample(event.physics_t);
            const auto &at = poses[event.die_index].position;
            if (event.is_clink) {
                ++clinks;
                check(std::abs((poses[1].position - poses[2].position).length() - 15.6f) < 0.01f,
                      "Clink coincides with the inner dice coming together");
            } else {
                if (!event.is_rock)
                    ++landings;
                check(std::abs(at.y() - ur::presentation::kDieRestingY) < 0.01f
                          && std::abs(at.x() - event.world_x) < 0.01f,
                      "Each tabletop sound matches the landing time and position");
            }
        }
        extra += landings > 12;
    }
    check(varied && clinks > 0 && clinks < 128 && extra > 0 && extra < 128,
          "Release timing, extra rebounds and stone contact vary across throws");
}

void test_second_player_camera()
{
    ur::presentation::DiceThrowSimulation sim;

    // 1) Dark Shale rolls on -Z, viewed from Dark Shale's seat (camera rotation ON).
    sim.prepare_throw(ur::DiceRoll::from_pattern(5), 1928, ur::Side::upper);
    const QVector3D upperTarget(-2, 10, -33);
    for (const QVector3D offset : {QVector3D(-21, 224, -297), QVector3D(1, 480, -50)}) {
        sim.prepare_camera(upperTarget + offset, upperTarget, 38.0f);
        auto prev = sim.sample_camera(0);
        check((prev.position - upperTarget - offset).length() < 0.01f, "Shot starts at second seat");
        for (int i = 1; i <= 100; ++i) {
            const auto shot = sim.sample_camera(i / 100.0f);
            check(shot.position.z() < shot.target.z(), "Second-seat close-up stays on Dark Shale's side");
            check((shot.position - prev.position).length() < 42.0f, "Second seat orbit is continuous");
            prev = shot;
        }
        const auto mid = sim.sample_camera(0.4f);
        check(mid.target.z() < -70.0f, "Second-seat close-up focuses on Dark Shale's landing zone");
        check((prev.position - upperTarget - offset).length() < 0.01f, "Shot returns to second seat");
    }

    // 2) Dark Shale rolls on -Z, viewed from Light Shell's fixed seat (camera rotation OFF / vs AI).
    const QVector3D lowerTarget(2, 10, 33);
    const QVector3D lowerOffset(21, 224, 297);
    sim.prepare_camera(lowerTarget + lowerOffset, lowerTarget, 38.0f);
    auto prev = sim.sample_camera(0);
    for (int i = 1; i <= 100; ++i) {
        const auto shot = sim.sample_camera(i / 100.0f);
        check(shot.position.z() > shot.target.z(), "Fixed-seat close-up views Dark Shale across the board");
        check((shot.position - prev.position).length() < 42.0f, "Fixed-seat across-board orbit is continuous");
        prev = shot;
    }
    const auto acrossMid = sim.sample_camera(0.5f);
    check(acrossMid.target.z() < -70.0f && acrossMid.position.y() > 80.0f,
          "Fixed-seat close-up cranes over the board rim to Dark Shale's dice");
    check((prev.position - lowerTarget - lowerOffset).length() < 0.01f, "Fixed-seat shot returns cleanly");
}

void test_two_sets_of_dice()
{
    QTemporaryDir tempDir;
    check(tempDir.isValid(), "Created save directory for two-set dice test");

    MatchController ctrl;
    ctrl.setSaveDirectory(tempDir.path());
    check(ctrl.dicePoses().size() == 8, "Board starts with two sets of four dice");

    ctrl.startTwoPlayers();
    const auto initial = ctrl.dicePoses();
    check(initial.size() == 8, "Two-player match keeps eight dice on the table");
    int upperCount = 0;
    int lowerCount = 0;
    for (const auto &entry : initial) {
        const auto map = entry.toMap();
        const int side = map["side"].toInt();
        const auto pos = map["position"].value<QVector3D>();
        check(!map["active"].toBool(), "No dice set is highlighted before the first roll");
        if (side == 0) {
            ++upperCount;
            check(pos.z() < -65.0f, "Dark Shale's dice rest on the -Z side");
        } else {
            ++lowerCount;
            check(pos.z() > 65.0f, "Light Shell's dice rest on the +Z side");
        }
    }
    check(upperCount == 4 && lowerCount == 4, "Four dice belong to each side");

    // Light Shell rolls first in the opening roll-off; Dark Shale's dice must stay still.
    ctrl.rollDice();
    ctrl.stepDiceFrame(0.4f);
    const auto duringLower = ctrl.dicePoses();
    for (int i = 0; i < 8; ++i) {
        const auto before = initial[i].toMap();
        const auto cur = duringLower[i].toMap();
        if (cur["side"].toInt() == 0) {
            check(!cur["active"].toBool(), "Inactive Dark Shale dice stay unhighlighted during Light roll");
            check(cur["position"].value<QVector3D>() == before["position"].value<QVector3D>(),
                  "Dark Shale dice do not move while Light Shell rolls");
        } else {
            check(cur["active"].toBool(), "Light Shell dice are active during Light roll");
        }
    }
    ctrl.skipDiceAnimation();
    const auto afterLower = ctrl.dicePoses();

    // Dark Shale rolls second in the opening roll-off; Light Shell's dice stay where they landed.
    check(ctrl.activeSide() == 0, "Opening roll-off passes to Dark Shale");
    ctrl.rollDice();
    ctrl.stepDiceFrame(0.4f);
    const auto duringUpper = ctrl.dicePoses();
    for (int i = 0; i < 8; ++i) {
        const auto before = afterLower[i].toMap();
        const auto cur = duringUpper[i].toMap();
        if (cur["side"].toInt() == 1) {
            check(!cur["active"].toBool(), "Light Shell dice lose active highlight when Dark Shale rolls");
            check(cur["position"].value<QVector3D>() == before["position"].value<QVector3D>(),
                  "Light Shell dice stay parked while Dark Shale rolls");
        } else {
            check(cur["active"].toBool(), "Dark Shale dice are active during Dark roll");
        }
    }
    ctrl.skipDiceAnimation();

    // Resuming the saved match restores the active highlight on the side that rolled last.
    MatchController resumed;
    resumed.setSaveDirectory(tempDir.path());
    resumed.resumeSavedMatch();
    int activeUpper = 0;
    int activeLower = 0;
    for (const auto &entry : resumed.dicePoses()) {
        const auto map = entry.toMap();
        if (map["active"].toBool()) {
            if (map["side"].toInt() == 0)
                ++activeUpper;
            else
                ++activeLower;
        }
    }
    check(activeUpper == 4 && activeLower == 0, "Resumed match highlights Dark Shale's latest roll");
}

void test_persisted_settings()
{
    QTemporaryDir tempDir;
    check(tempDir.isValid(), "Created temporary directory for settings persistence test");

    {
        MatchController ctrl;
        ctrl.setSaveDirectory(tempDir.path());
        ctrl.setDifficulty(3);
        ctrl.setDiceCameraMode(MatchController::DiceCamEveryRoll);
        ctrl.setEnvironmentSetting(MatchController::EnvCourtyardUr);
        ctrl.setGraphicsQuality(2);
        ctrl.setDetailedBoardMesh(true);
        ctrl.setWeatheredBoard(false);
        ctrl.setSoundMuted(true);
        ctrl.setMusicVolume(0.85f);
        ctrl.setEffectsVolume(0.35f);
        ctrl.setFlipBoardTwoPlayer(false);
        ctrl.setShowRouteHints(false);
        ctrl.setFastMoves(true);
    }

    MatchController reloaded;
    reloaded.setSaveDirectory(tempDir.path());
    check(reloaded.difficulty() == 3, "Persisted difficulty restored");
    check(reloaded.diceCameraMode() == MatchController::DiceCamEveryRoll, "Persisted dice camera mode restored");
    check(reloaded.environmentSetting() == MatchController::EnvCourtyardUr, "Persisted environment restored");
    check(reloaded.graphicsQuality() == 2, "Persisted graphics quality restored");
    check(reloaded.detailedBoardMesh(), "Persisted board mesh detail restored");
    check(!reloaded.weatheredBoard(), "Persisted board finish restored");
    check(reloaded.soundMuted(), "Persisted mute state restored");
    check(std::abs(reloaded.musicVolume() - 0.85f) < 0.01f, "Persisted music volume restored");
    check(std::abs(reloaded.effectsVolume() - 0.35f) < 0.01f, "Persisted effects volume restored");
    check(!reloaded.flipBoardTwoPlayer(), "Persisted two-player flip setting restored");
    check(!reloaded.showRouteHints(), "Persisted route hints setting restored");
    check(reloaded.fastMoves(), "Persisted fast moves setting restored");

    // Verify DiceCamOff keeps the camera fixed AND preserves natural 2.45 s dice physics.
    reloaded.setDiceCameraMode(MatchController::DiceCamOff);
    reloaded.startTwoPlayers();
    reloaded.rollDice();
    check(reloaded.isRolling() && !reloaded.cinematicCameraActive(),
          "DiceCamOff disables cinematic camera during a throw");
    for (int i = 0; i < 60; ++i)
        reloaded.stepDiceFrame(1.0f / 60);
    check(reloaded.isRolling() && std::abs(reloaded.diceAnimProgress() - 1.0f / 2.45f) < 0.001f,
          "DiceCamOff keeps natural 2.45s dice throw speed instead of rushing");
    reloaded.skipDiceAnimation();

    // Verify DiceCamEveryRoll enables cinematic camera following during a throw.
    reloaded.setDiceCameraMode(MatchController::DiceCamEveryRoll);
    reloaded.startTwoPlayers();
    reloaded.rollDice();
    check(reloaded.isRolling() && reloaded.cinematicCameraActive(),
          "DiceCamEveryRoll enables cinematic camera following during a throw");
    reloaded.skipDiceAnimation();
}

void test_dice_frame_pacing()
{
    QTemporaryDir tempDir;
    check(tempDir.isValid(), "Created save directory for frame pacing");
    for (int fps : {10, 16, 24, 30, 60, 144}) {
        MatchController ctrl;
        ctrl.setSaveDirectory(tempDir.path());
        ctrl.setDiceCameraMode(MatchController::DiceCamEveryRoll);
        ctrl.startTwoPlayers();
        ctrl.rollDice();
        const int total = ctrl.lastRollTotal();
        const float dt = 1.0f / fps;
        for (int i = 0; i < fps; ++i)
            ctrl.stepDiceFrame(dt);
        check(std::abs(ctrl.diceAnimProgress() - 1.0f / 3.45f) < 0.0001f,
              "One second of frames advances the same fraction of the cinematic at every refresh rate");
        int frames = fps;
        while (ctrl.isRolling() && frames < 4 * fps) {
            ctrl.stepDiceFrame(dt);
            ++frames;
        }
        check(std::abs(frames * dt - 3.45f) <= dt + 0.0001f, "Roll ends within one frame of its duration");
        check(!ctrl.isRolling() && ctrl.diceAnimProgress() == 1.0f, "Roll reaches the final pose");
        ctrl.stepDiceFrame(dt);
        check(ctrl.lastRollTotal() == total && ctrl.canRoll(), "Extra frames preserve the opening roll");
    }
}

void test_controller_skip_and_save_resume()
{
    QTemporaryDir tempDir;
    check(tempDir.isValid(), "Created temporary save directory");

    MatchController ctrl;
    ctrl.setSaveDirectory(tempDir.path());
    ctrl.startTwoPlayers();
    check(!ctrl.inTitleScreen(), "Left title screen");
    check(ctrl.flipBoardTwoPlayer(), "Two players view the board from their own seats by default");
    check(ctrl.phase() == static_cast<int>(ur::Phase::OpeningRollOff), "Starts in OpeningRollOff");
    check(ctrl.canRoll(), "Human can roll opening throw");

    // Roll and skip immediately: verify roll result is preserved and game advances cleanly.
    int safety = 0;
    while (ctrl.phase() == static_cast<int>(ur::Phase::OpeningRollOff) && safety < 50) {
        ++safety;
        ctrl.rollDice();
        check(ctrl.isRolling(), "Dice enter rolling state");
        const int recordedTotal = ctrl.lastRollTotal();
        ctrl.skipDiceAnimation();
        check(!ctrl.isRolling(), "Skip ends rolling immediately");
        check(!ctrl.cinematicCameraActive(), "Skip exits cinematic camera");
        check(ctrl.lastRollTotal() == recordedTotal, "Skip preserves exact roll result");
    }
    check(ctrl.phase() == static_cast<int>(ur::Phase::AwaitingRoll),
          "Opening roll-off resolves to AwaitingRoll");

    // Roll until we get a non-zero roll with a legal move, select it, and confirm!
    safety = 0;
    while (ctrl.phase() == static_cast<int>(ur::Phase::AwaitingRoll) && safety < 50) {
        ++safety;
        ctrl.rollDice();
        ctrl.skipDiceAnimation();
    }
    check(ctrl.phase() == static_cast<int>(ur::Phase::AwaitingMove), "Reached AwaitingMove");
    ctrl.requestHint();
    check(!ctrl.hintMessage().isEmpty(), "Explain Move produces explanation");
    check(ctrl.selectedFrom() >= 0 && ctrl.previewTo() >= 1, "Hint selects and previews legal move");
    ctrl.confirmSelectedMove();

    check(ctrl.moveAnimating(), "Move waits for the frame driver");
    ctrl.skipMoveAnimation();
    const int expectedPhase = ctrl.phase();
    const int expectedSide = ctrl.activeSide();
    const int expectedLowerRes = ctrl.lowerReserve();
    const int expectedUpperRes = ctrl.upperReserve();
    const int expectedTurn = ctrl.turnNumber();

    // Resume into a brand-new controller instance and verify exact state!
    MatchController resumed;
    resumed.setSaveDirectory(tempDir.path());
    check(resumed.hasSavedMatch(), "Autosave file detected by new controller");
    resumed.resumeSavedMatch();
    check(!resumed.inTitleScreen(), "Resumed directly onto table");
    check(resumed.phase() == expectedPhase, "Resumed phase matches");
    check(resumed.activeSide() == expectedSide, "Resumed active side matches");
    check(resumed.lowerReserve() == expectedLowerRes, "Resumed lower reserve matches");
    check(resumed.upperReserve() == expectedUpperRes, "Resumed upper reserve matches");
    check(resumed.turnNumber() == expectedTurn, "Resumed turn number matches");
}

void saveScenario(const QTemporaryDir &dir, const ur::MatchRecord &record)
{
    QFile file(dir.filePath("autosave.json"));
    check(file.open(QIODevice::WriteOnly), "Open scenario save");
    const auto json = ur::serialize_match_json(record);
    check(file.write(json.data(), json.size()) == static_cast<qint64>(json.size()), "Save scenario");
}

ur::RecordedAction roll(int total)
{
    return ur::RecordedAction::make_roll(ur::DiceRoll::from_pattern((1 << total) - 1));
}

QVector3D position(MatchController &ctrl, int id)
{
    const auto index = ctrl.counters()->index(id, 0);
    return {index.data(CounterModel::XRole).toFloat(), index.data(CounterModel::YRole).toFloat(),
            index.data(CounterModel::ZRole).toFloat()};
}

QVariantMap moveTarget(MatchController &ctrl, int id)
{
    return ctrl.counters()->index(id, 0).data(CounterModel::MoveTargetRole).toMap();
}

void test_counter_motion()
{
    using ur::presentation::CounterMotion;
    const QVector3D start(-128.75f, 24, 34), corner(-128.75f, 24, 0), end(-93.25f, 24, 0);
    const CounterMotion hop({{start}, {corner}, {end}}, 0, {}, false);
    check(hop.mover(0).position == start, "Motion starts at the origin");
    check(hop.mover(207).rotation.length() > 2 && hop.mover(207).position.y() > 30,
          "Counter lifts and tilts in flight");
    check(hop.mover(300).position == corner, "The counter touches down at the corner");
    check(hop.mover(390).position.z() == 0, "Turn follows the shared row");
    check(hop.mover(hop.arrivalMs() + 45).scaleY < 0.9f, "Landing compresses the counter");
    const auto final = hop.mover(hop.durationMs());
    check(final.position == end && final.rotation.isNull() && final.scaleY == 1,
          "Counter settles flat at the destination");

    for (bool fast : {false, true}) {
        const CounterMotion over({{start}, {corner, true}, {end}}, 0, {}, fast);
        for (int ms = 0; ms <= over.durationMs(); ++ms) {
            const auto p = over.mover(ms).position;
            check(p.x() == start.x() || p.z() == end.z(), "Neither speed cuts across the corner");
            if (std::hypot(p.x() - corner.x(), p.z() - corner.z()) < 21.4f)
                check(p.y() > 28.84f, "Clear a counter occupying the intermediate square");
        }
    }
}

void test_route_and_input()
{
    QTemporaryDir dir;
    ur::MatchRecord rec;
    rec.skip_opening_roll_off = true;
    rec.actions = {roll(4)};
    saveScenario(dir, rec);
    MatchController ctrl;
    ctrl.setSaveDirectory(dir.path());
    ctrl.resumeSavedMatch();
    const auto stationary = position(ctrl, 0);
    const auto entry = moveTarget(ctrl, 1);
    check(entry["rosette"].toBool() && entry["position"].value<QVector3D>() == ctrl.squareWorldPos(0, 2)
              && moveTarget(ctrl, 4) == entry && moveTarget(ctrl, 7).isEmpty(),
          "Each legal reserve disc previews its rosette, excluding the other side");
    check(ctrl.selectedFrom() < 0 && ctrl.previewPath().isEmpty(), "Hover data leaves selection untouched");
    ctrl.selectCounterById(1);
    ctrl.selectCounterById(4);
    check(!ctrl.moveAnimating() && position(ctrl, 1).y() == 0 && position(ctrl, 4).y() > 0,
          "Changing reserve choice lifts only the chosen piece");
    ctrl.selectCounterById(4);
    check(!ctrl.moveAnimating() && ctrl.selectedFrom() < 0 && ctrl.previewTo() < 0
              && position(ctrl, 4).y() == 0,
          "Clicking the already-selected piece cancels the move instead of confirming");
    ctrl.selectCounterById(4);
    ctrl.confirmSelectedMove();
    check(moveTarget(ctrl, 4).isEmpty(), "No stale preview during a move");
    const auto path = ctrl.lastMovePath();
    check(path.size() == 4, "Entry exposes four route centres");
    for (int i = 0; i < path.size(); ++i) {
        const auto point = path[i].toMap();
        const auto square = ctrl.squareWorldPos(3 - i, 2);
        check(point["pieceId"].toInt() == 4 && point["step"].toInt() == i + 1
              && point["x"].toFloat() == square.x() && point["z"].toFloat() == square.z(),
              "The selected reserve piece follows its own lane");
    }
    ctrl.rollDice();
    ctrl.selectOrigin(0);
    ctrl.confirmSelectedMove();
    ctrl.requestHint();
    check(ctrl.moveAnimating() && !ctrl.isRolling() && !ctrl.canRoll() && ctrl.selectedFrom() == -1,
          "No roll, selection or second move during travel");
    ctrl.stepMoveFrame(0.365f);
    check(position(ctrl, 4) == ctrl.squareWorldPos(3, 2) && position(ctrl, 0) == stationary,
          "Entry visits square one while unchosen counters stay in their slots");
    check(ctrl.rosettePulseStep() == -1, "No premature shimmer");
    ctrl.stepMoveFrame(0.57f);
    check(ctrl.rosettePulseStep() == 4 && !ctrl.canRoll(), "Rosette responds during settle");
    ctrl.stepMoveFrame(0.10f);
    check(!ctrl.moveAnimating() && ctrl.canRoll() && ctrl.activeSide() == 1 && ctrl.lowerReserve() == 6,
          "Four-square entry finishes calmly and awards the bonus roll");

    rec.actions.push_back(ur::RecordedAction::make_move(0, 4));
    rec.actions.push_back(roll(4));
    saveScenario(dir, rec);
    ctrl.resumeSavedMatch();
    check(moveTarget(ctrl, 0).isEmpty() && !moveTarget(ctrl, 6).isEmpty(),
          "Occupied entry square blocks reserve previews");
    check(!ctrl.doubleClickCounterById(0), "Double-clicking a blocked reserve counter does not move");
    check(ctrl.doubleClickCounterById(6) && ctrl.moveAnimating(),
          "Double-clicking any legal on-board counter confirms its move immediately");
    ctrl.stepMoveFrame(0.300f);
    check(position(ctrl, 6) == ctrl.squareWorldPos(0, 1), "Double-clicked counter turns onto square five");
    ctrl.stepMoveFrame(0.70f);
    check(!ctrl.moveAnimating() && position(ctrl, 6) == ctrl.squareWorldPos(3, 1),
          "Double-clicked move finishes normally");
    ctrl.setFastMoves(true);
    saveScenario(dir, rec);
    ctrl.resumeSavedMatch();
    ctrl.selectOrigin(4);
    ctrl.confirmSelectedMove();
    ctrl.stepMoveFrame(0.56f);
    check(!ctrl.moveAnimating() && ctrl.canRoll(), "Fast mode shortens route travel");

    saveScenario(dir, rec);
    ctrl.resumeSavedMatch();
    ctrl.selectOrigin(4);
    ctrl.confirmSelectedMove();
    ctrl.startTwoPlayers();
    ctrl.stepMoveFrame(2);
    check(!ctrl.moveAnimating() && ctrl.lastMovePath().isEmpty() && ctrl.lowerReserve() == 7,
          "Restart discards the old track");
}

void test_ai_move_handoff()
{
    QTemporaryDir dir;
    ur::MatchRecord rec;
    rec.mode = "vs_computer";
    rec.skip_opening_roll_off = true;
    rec.first_roller = ur::Side::upper;
    rec.actions = {roll(4)};
    saveScenario(dir, rec);
    MatchController ctrl;
    ctrl.setSaveDirectory(dir.path());
    bool sawPreview = false;
    QObject::connect(&ctrl, &MatchController::selectionChanged, &ctrl, [&] {
        const auto preview = ctrl.aiPreview();
        if (preview.isEmpty())
            return;
        sawPreview = true;
        check(!ctrl.humanTurn() && !ctrl.moveAnimating() && ctrl.selectedFrom() < 0
                  && moveTarget(ctrl, 7).isEmpty(), "Computer preview is passive");
        check(preview["pieceId"].toInt() == 7 && preview["rosette"].toBool()
                  && preview["position"].value<QVector3D>() == ctrl.squareWorldPos(0, 0),
              "Computer shows the chosen reserve and first rosette");
    });
    QEventLoop wait;
    QObject::connect(&ctrl, &MatchController::stateChanged, &wait, [&] {
        if (ctrl.moveAnimating() || ctrl.isRolling())
            wait.quit();
    });
    QTimer::singleShot(3000, &wait, &QEventLoop::quit);
    ctrl.resumeSavedMatch();
    wait.exec();
    check(sawPreview && ctrl.aiPreview().isEmpty(), "AI preview clears as the move begins");
    check(ctrl.moveAnimating() && !ctrl.humanTurn(), "AI starts its own counter track");
    // Hold the frame clock past the normal delay for the next AI roll.
    QTimer::singleShot(650, &wait, &QEventLoop::quit);
    wait.exec();
    check(ctrl.moveAnimating() && !ctrl.isRolling(), "Bonus roll waits for the AI counter");
    ctrl.stepMoveFrame(1.05f);
    check(!ctrl.moveAnimating() && ctrl.upperReserve() == 6, "AI move finishes at the same calm pace");
    QTimer::singleShot(1500, &wait, &QEventLoop::quit);
    wait.exec();
    check(ctrl.isRolling() && !ctrl.cinematicCameraActive(),
          "Computer takes its bonus roll without moving the player's camera");
    ctrl.returnToTitle();
}

void test_bearing_off()
{
    QTemporaryDir dir;
    ur::MatchRecord rec;
    rec.skip_opening_roll_off = true;
    const auto move = ur::RecordedAction::make_move;
    for (int i = 0; i < 6; ++i) {
        rec.actions.insert(rec.actions.end(), {roll(4), move(0, 4), roll(4), move(4, 8),
                           roll(4), move(8, 12), roll(0), roll(3), move(12, 15), roll(0)});
    }
    rec.actions.insert(rec.actions.end(), {roll(4), move(0, 4), roll(4), move(4, 8),
                       roll(4), move(8, 12), roll(0), roll(3)});
    saveScenario(dir, rec);
    MatchController ctrl;
    ctrl.setSaveDirectory(dir.path());
    ctrl.resumeSavedMatch();
    check(ctrl.lowerFinished() == 6, "Resumed with six counters home");
    const auto exit = moveTarget(ctrl, 0);
    check(exit["exit"].toBool() && exit["position"].value<QVector3D>() == ctrl.exitBeaconWorldPos(1),
          "Bearing off previews the active side's exit");
    // Double-clicking a counter that can bear off selects and confirms immediately.
    check(!ctrl.doubleClickCounterById(7), "Double-clicking opponent counter does not confirm");
    ctrl.selectCounterById(0);
    check(ctrl.selectedFrom() == 12 && ctrl.previewIsExit(), "First click selects bearing-off counter");
    check(ctrl.doubleClickCounterById(0) && ctrl.moveAnimating(),
          "Double-clicking bearing-off counter confirms immediately");
    ctrl.skipMoveAnimation();
    check(ctrl.winnerSide() == 1 && ctrl.lowerFinished() == 7,
          "Double-click bearing off completes the match");

    // Verify double-clicking the underlying square also confirms bearing off, and non-exit moves stay ignored.
    saveScenario(dir, rec);
    ctrl.resumeSavedMatch();
    check(ctrl.doubleClickSquare(7, 1) && ctrl.moveAnimating(),
          "Double-clicking the square under a bearing-off counter confirms immediately");
    ctrl.skipMoveAnimation();

    // Verify the standard select + confirm path still works as before.
    saveScenario(dir, rec);
    ctrl.resumeSavedMatch();
    ctrl.selectOrigin(12);
    ctrl.confirmSelectedMove();
    ctrl.stepMoveFrame(0.485f);
    check(ctrl.winnerSide() < 0 && position(ctrl, 0) == ctrl.squareWorldPos(6, 2),
          "Last piece crosses the exit rosette before victory");
    ctrl.stepMoveFrame(0.40f);
    check(ctrl.winnerSide() == 1 && ctrl.lowerFinished() == 7 && !ctrl.hasSavedMatch(),
          "Victory appears after the final counter lands");
    check(position(ctrl, 0) == QVector3D(93.25f, 9.7f, 103), "Final counter tops the first stack");
}

void test_capture_clicking_opponent_counter()
{
    QTemporaryDir tempDir;
    check(tempDir.isValid(), "Created temporary directory for capture click test");

    // Craft a saved match where Lower is on step 5, Upper is on step 7, and Lower rolls 2!
    ur::MatchRecord rec;
    rec.mode = "two_players";
    rec.skip_opening_roll_off = true;
    rec.first_roller = ur::Side::lower;
    // Lower enters on 4 (rosette -> bonus roll), moves 4->5 (roll 1), turn to Upper;
    // Upper enters on 4 (rosette -> bonus roll), moves 4->7 (roll 3), turn to Lower;
    // Lower rolls 2 (pattern 3) -> 5 captures 7!
    rec.actions = {
        ur::RecordedAction::make_roll(ur::DiceRoll::from_pattern(15)), // Lower rolls 4
        ur::RecordedAction::make_move(0, 4),                           // Lower 0->4 (rosette)
        ur::RecordedAction::make_roll(ur::DiceRoll::from_pattern(1)),  // Lower rolls 1
        ur::RecordedAction::make_move(4, 5),                           // Lower 4->5
        ur::RecordedAction::make_roll(ur::DiceRoll::from_pattern(15)), // Upper rolls 4
        ur::RecordedAction::make_move(0, 4),                           // Upper 0->4 (rosette)
        ur::RecordedAction::make_roll(ur::DiceRoll::from_pattern(7)),  // Upper rolls 3
        ur::RecordedAction::make_move(4, 7),                           // Upper 4->7
        ur::RecordedAction::make_roll(ur::DiceRoll::from_pattern(3)),  // Lower rolls 2 -> 5 can capture 7!
    };

    saveScenario(tempDir, rec);

    MatchController ctrl;
    ctrl.setSaveDirectory(tempDir.path());
    ctrl.resumeSavedMatch();

    check(ctrl.phase() == static_cast<int>(ur::Phase::AwaitingMove), "Resumed into capture position");
    check(ctrl.upperReserve() == 6, "Upper has 1 piece on board (6 in reserve)");

    // Find the pieceId of Lower's counter on step 5 and Upper's counter on step 7.
    int lowerId = -1;
    int upperId = -1;
    auto *model = ctrl.counters();
    for (int i = 0; i < model->rowCount(); ++i) {
        const QModelIndex idx = model->index(i, 0);
        const int side = model->data(idx, CounterModel::SideRole).toInt();
        const int step = model->data(idx, CounterModel::StepRole).toInt();
        const int pid = model->data(idx, CounterModel::PieceIdRole).toInt();
        if (side == 1 && step == 5) lowerId = pid;
        if (side == 0 && step == 7) upperId = pid;
    }
    check(lowerId >= 0 && upperId >= 0, "Located both attacking and target counters");

    const auto capture = moveTarget(ctrl, lowerId);
    check(capture["capture"].toBool() && moveTarget(ctrl, upperId).isEmpty(),
          "Only the attacker receives a capture preview");

    // 1) Click my counter -> previews capture on step 7.
    ctrl.selectCounterById(lowerId);
    check(ctrl.selectedFrom() == 5 && ctrl.previewTo() == 7 && ctrl.previewIsCapture(),
          "Selecting attacking counter previews capture");

    check(capture["position"].value<QVector3D>() == ctrl.previewDestPos()
              && !moveTarget(ctrl, 0)["capture"].toBool() && ctrl.selectedFrom() == 5,
          "Hovering another option preserves the selected capture");

    // 2) Click opponent's counter directly -> MUST confirm the capture and send Upper back to reserve!
    ctrl.selectCounterById(upperId);
    const auto target = ctrl.squareWorldPos(2, 1);
    ctrl.stepMoveFrame(0.52f);
    check(ctrl.moveAnimating() && ctrl.upperReserve() == 6 && ctrl.activeSide() == 1,
          "Capture holds the turn until both counters settle");
    check(position(ctrl, upperId) == target && std::abs(position(ctrl, lowerId).distanceToPoint(target) - 21.4f) < 0.01f,
          "The rims meet and pause without overlap");
    check(ctrl.captureOffset().length() > 0 && ctrl.captureOffset().length() <= 1.5f,
          "Bounded camera impulse at contact");

    MatchController resumed;
    resumed.setSaveDirectory(tempDir.path());
    resumed.resumeSavedMatch();
    check(!resumed.moveAnimating() && resumed.upperReserve() == 7 && resumed.canRoll(),
          "Mid-capture save contains exactly one completed move");
    ctrl.stepMoveFrame(0.28f);
    check(position(ctrl, lowerId) == target && position(ctrl, upperId).y() > 24 && !ctrl.canRoll(),
          "Attacker settles while victim arcs to the reserve");
    ctrl.stepMoveFrame(0.46f);
    check(!ctrl.moveAnimating() && ctrl.captureOffset().isNull() && ctrl.upperReserve() == 7
          && position(ctrl, upperId) == QVector3D(-77, 0, -126), "Victim returns to its stable tray slot");
    saveScenario(tempDir, rec);
    ctrl.resumeSavedMatch();
    ctrl.selectOrigin(5);
    ctrl.confirmSelectedMove();
    ctrl.stepMoveFrame(0.52f);
    ctrl.skipMoveAnimation();
    ctrl.skipMoveAnimation();
    check(ctrl.captureOffset().isNull() && ctrl.upperReserve() == 7 && ctrl.canRoll(),
          "Skipping at impact clears the shake and completes the capture once");
    check(ctrl.phase() == static_cast<int>(ur::Phase::AwaitingRoll), "Turn advanced after capture");
}

void test_masters_controller_flow()
{
    QTemporaryDir tempDir;
    check(tempDir.isValid(), "Created temp dir for Masters controller test");

    MatchController ctrl;
    ctrl.setSaveDirectory(tempDir.path());
    ctrl.setRuleset(MatchController::RulesMasters);
    check(ctrl.mastersRules() && ctrl.diceCount() == 3, "Switching to Masters sets 3 dice");

    // Only 3 dice per side (6 total) should be marked visible in dicePoses.
    int visibleDice = 0;
    for (const auto &v : ctrl.dicePoses()) {
        if (v.toMap().value("visible").toBool())
            ++visibleDice;
    }
    check(visibleDice == 6, "Masters shows exactly 3 dice per side (6 visible total)");

    // Build a Masters scenario with Upper on step 16 (6,0) and Lower on step 8 (3,1),
    // then roll all-blank (=4) -> Lower 8 -> 12 captures Upper on 16 by clicking Upper's counter!
    ur::MatchRecord rec;
    rec.ruleset = "masters";
    rec.mode = "two_players";
    rec.first_roller = ur::Side::lower;
    rec.skip_opening_roll_off = true;
    const auto roll = [](std::uint8_t p) { return ur::RecordedAction::make_roll(ur::DiceRoll::from_pattern(p)); };
    const auto move = [](int f, int t) { return ur::RecordedAction::make_move(f, t); };
    // Lower: 0->4 (0b000=4, bonus) -> 4->8 (0b000=4, bonus) -> 0->1 (0b001=1, end turn)
    // Upper: 0->4 (4, bonus) -> 4->8 (4, captures Lower? no, put Upper first then Lower!)
    // Actually: Upper moves 0->4->8->12->16 (four all-blank 4s, all rosettes!), then 0->1 (ends turn).
    // Then Lower moves 0->4->8 (two 4s, all rosettes!), then rolls 4 (0b000) -> 8->12 captures Upper at 16!
    rec.first_roller = ur::Side::upper;
    rec.actions = {
        roll(0), move(0, 4),   // Upper 0->4 (rosette)
        roll(0), move(4, 8),   // Upper 4->8 (rosette)
        roll(0), move(8, 12),  // Upper 8->12 (rosette)
        roll(0), move(12, 16), // Upper 12->16 (rosette)
        roll(1), move(0, 1),   // Upper 0->1 (turn -> Lower)
        roll(0), move(0, 4),   // Lower 0->4 (rosette)
        roll(0), move(4, 8),   // Lower 4->8 (rosette)
        roll(0),               // Lower rolls all-blank (= 4!) -> 8->12 captures Upper at 16!
    };
    // Save Masters scenario into its per-ruleset autosave file and verify Finkel & Masters stay isolated.
    {
        QFile file(tempDir.path() + QStringLiteral("/autosave-masters.json"));
        check(file.open(QIODevice::WriteOnly | QIODevice::Truncate), "Wrote Masters autosave");
        const std::string json = ur::serialize_match_json(rec);
        file.write(json.data(), static_cast<qint64>(json.size()));
    }

    MatchController resumed;
    resumed.setSaveDirectory(tempDir.path());
    resumed.setRuleset(MatchController::RulesFinkel);
    check(!resumed.hasSavedMatch(), "Finkel shows no saved match when only Masters is saved");
    resumed.setRuleset(MatchController::RulesMasters);
    check(resumed.hasSavedMatch(), "Switching to Masters reveals the saved Masters match");
    resumed.resumeSavedMatch();
    check(resumed.mastersRules() && resumed.diceCount() == 3,
          "Resuming Masters save stays in Masters ruleset");
    check(resumed.lastRollTotal() == 4 && resumed.lastRollDice().size() == 3,
          "All-blank 3-dice roll reports total 4 and 3 pips");

    // Verify starting a Finkel match keeps the Masters autosave intact.
    MatchController both;
    both.setSaveDirectory(tempDir.path());
    both.setRuleset(MatchController::RulesFinkel);
    both.startTwoPlayers();
    both.returnToTitle();
    check(both.hasSavedMatch(), "Finkel now has its own saved match");
    both.setRuleset(MatchController::RulesMasters);
    check(both.hasSavedMatch(), "Masters saved match is still preserved independently");

    // Find Upper's counter on step 16 (at (6,0)) and click it to preview + confirm capture!
    int upper16Id = -1;
    const auto *model = resumed.counters();
    for (int i = 0; i < model->rowCount(); ++i) {
        const auto idx = model->index(i, 0);
        if (model->data(idx, CounterModel::SideRole).toInt() == 0
            && model->data(idx, CounterModel::StepRole).toInt() == 16) {
            upper16Id = model->data(idx, CounterModel::PieceIdRole).toInt();
        }
    }
    check(upper16Id >= 0, "Found Upper counter on Masters step 16");
    resumed.selectCounterById(upper16Id);
    check(resumed.selectedFrom() == 8 && resumed.previewTo() == 12 && resumed.previewIsCapture(),
          "Clicking Upper counter on step 16 previews Lower capture 8 -> 12");
    resumed.selectCounterById(upper16Id);
    resumed.skipMoveAnimation();
    check(resumed.upperReserve() == 6 && resumed.activeSide() == 1 && resumed.canRoll(),
          "Confirming end-loop capture returns Upper to reserve and grants Lower bonus roll");
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("RoyalGameOfUrTest"));
    QCoreApplication::setOrganizationName(QStringLiteral("RoyalGameOfUrTest"));

    test_dice_simulation_all_16_patterns();
    test_throw_variation();
    test_second_player_camera();
    test_two_sets_of_dice();
    test_persisted_settings();
    test_dice_frame_pacing();
    test_controller_skip_and_save_resume();
    test_counter_motion();
    test_route_and_input();
    test_ai_move_handoff();
    test_bearing_off();
    test_capture_clicking_opponent_counter();
    test_masters_controller_flow();

    if (failures > 0) {
        std::cerr << failures << " controller test(s) failed\n";
        return 1;
    }
    std::cout << "All presentation & dice physics tests passed.\n";
    return 0;
}
