#include "dice_physics.h"
#include "match_controller.h"

#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>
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
    ur::presentation::DiceThrowSimulation sim;
    for (std::uint8_t pattern = 0; pattern < 16; ++pattern) {
        const auto roll = ur::DiceRoll::from_pattern(pattern);
        sim.prepare_throw(roll, 1000 + pattern, pattern % 2 ? ur::Side::upper : ur::Side::lower);
        const auto rest = sim.resting_poses();
        const auto at_one = sim.sample(1.0f);

        for (std::size_t i = 0; i < 4; ++i) {
            check(rest[i].marked == roll.dice[i], "Die marked flag matches pattern");
            check(std::abs(rest[i].position.y() - ur::presentation::kDieRestingY) < 0.01f,
                  "Die rests flush on table");
            check((rest[i].position - at_one[i].position).length() < 0.001f,
                  "resting_poses matches sample(1.0)");
            // Ensure no overlap between any pair of dice at rest (edge=19mm -> circumradius ~11mm).
            for (std::size_t j = i + 1; j < 4; ++j) {
                const float dist = (rest[i].position - rest[j].position).length();
                check(dist > 17.5f, "Settled dice do not overlap");
            }
        }
    }

    // Verify 3-act cinematic camera begins and ends smoothly at exact user anchor.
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

void test_dice_frame_pacing()
{
    QTemporaryDir tempDir;
    check(tempDir.isValid(), "Created save directory for frame pacing");
    for (int fps : {30, 60, 144}) {
        MatchController ctrl;
        ctrl.setSaveDirectory(tempDir.path());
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

    const QString savePath = tempDir.path() + QStringLiteral("/autosave.json");
    {
        QFile f(savePath);
        check(f.open(QIODevice::WriteOnly), "Opened capture test save file");
        const std::string json = ur::serialize_match_json(rec);
        f.write(json.data(), static_cast<qint64>(json.size()));
    }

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

    // 1) Click my counter -> previews capture on step 7.
    ctrl.selectCounterById(lowerId);
    check(ctrl.selectedFrom() == 5 && ctrl.previewTo() == 7 && ctrl.previewIsCapture(),
          "Selecting attacking counter previews capture");

    // 2) Click opponent's counter directly -> MUST confirm the capture and send Upper back to reserve!
    ctrl.selectCounterById(upperId);
    check(ctrl.upperReserve() == 7, "Clicking opponent counter confirmed capture and returned it to reserve");
    check(ctrl.phase() == static_cast<int>(ur::Phase::AwaitingRoll), "Turn advanced after capture");
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("RoyalGameOfUrTest"));
    QCoreApplication::setOrganizationName(QStringLiteral("RoyalGameOfUrTest"));

    test_dice_simulation_all_16_patterns();
    test_dice_frame_pacing();
    test_controller_skip_and_save_resume();
    test_capture_clicking_opponent_counter();

    if (failures > 0) {
        std::cerr << failures << " controller test(s) failed\n";
        return 1;
    }
    std::cout << "All presentation & dice physics tests passed.\n";
    return 0;
}
