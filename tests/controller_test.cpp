#include "dice_physics.h"
#include "match_controller.h"

#include <QCoreApplication>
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

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("RoyalGameOfUrTest"));
    QCoreApplication::setOrganizationName(QStringLiteral("RoyalGameOfUrTest"));

    test_dice_simulation_all_16_patterns();
    test_controller_skip_and_save_resume();

    if (failures > 0) {
        std::cerr << failures << " controller test(s) failed\n";
        return 1;
    }
    std::cout << "All presentation & dice physics tests passed.\n";
    return 0;
}
