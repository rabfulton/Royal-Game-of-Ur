#include "match_controller.h"

#include <QDir>
#include <QFile>
#include <QMetaObject>
#include <QPointer>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QVariantMap>

#include <algorithm>
#include <memory>
#include <thread>

namespace {

// Exact plaque centres in Qt local space (mm) from docs/models.md.
constexpr std::array<float, 8> kColX = {
    -128.75f, -93.25f, -57.75f, -22.25f, 17.75f, 53.25f, 93.25f, 128.75f
};
constexpr std::array<float, 3> kRowZ = {-34.0f, 0.0f, 34.0f};
constexpr float kBoardTopY = 24.0f;

// First reflection delay (ms) and level, indexed by EnvironmentSetting.
constexpr std::array<ur::audio::DiceAcoustics, 5> kDiceAcoustics = {{
    {17.f, 0.12f},  // Courtyard
    {21.f, 0.045f}, // River terrace
    { 9.f, 0.15f},  // Workshop
    { 7.f, 0.19f},  // Lamplit room
    {15.f, 0.22f},  // Museum
}};

// Reserve staging pockets (7 counters neatly nestled beside each player's wide entry end).
constexpr std::array<std::pair<float, float>, 7> kReserveOffsets = {{
    {-142.0f, 103.0f},
    {-116.0f, 103.0f},
    {-90.0f, 103.0f},
    {-64.0f, 103.0f},
    {-129.0f, 126.0f},
    {-103.0f, 126.0f},
    {-77.0f, 126.0f},
}};

} // namespace

// --- CounterModel ---

CounterModel::CounterModel(QObject *parent) : QAbstractListModel(parent)
{
    for (int i = 0; i < 7; ++i) {
        m_items[static_cast<std::size_t>(i)] = Item{i, ur::Side::lower, i, 0};
        m_items[static_cast<std::size_t>(7 + i)] = Item{7 + i, ur::Side::upper, i, 0};
    }
}

int CounterModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_items.size());
}

QVariant CounterModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= static_cast<int>(m_items.size()))
        return {};
    const auto &item = m_items[static_cast<std::size_t>(index.row())];
    switch (role) {
    case PieceIdRole: return item.id;
    case SideRole: return static_cast<int>(ur::side_index(item.side));
    case StepRole: return item.step;
    case XRole: return item.pose.position.x();
    case YRole: return item.pose.position.y();
    case ZRole: return item.pose.position.z();
    case RotationRole: return item.pose.rotation;
    case ScaleRole: return item.pose.scaleY;
    case GroundRole: return item.pose.groundY;
    case MoveTargetRole: return item.moveTarget;
    case SelectedRole: return item.selected;
    case HintedRole: return item.hinted;
    case InReserveRole: return item.step == 0;
    case FinishedRole: return item.step >= m_exitStep;
    default: return {};
    }
}

QHash<int, QByteArray> CounterModel::roleNames() const
{
    return {
        {PieceIdRole, "pieceId"},
        {SideRole, "side"},
        {StepRole, "step"},
        {XRole, "posX"},
        {YRole, "posY"},
        {ZRole, "posZ"},
        {RotationRole, "poseRotation"},
        {ScaleRole, "poseScaleY"},
        {GroundRole, "groundY"},
        {MoveTargetRole, "moveTarget"},
        {SelectedRole, "selected"},
        {HintedRole, "hinted"},
        {InReserveRole, "inReserve"},
        {FinishedRole, "finished"},
    };
}

void CounterModel::setPose(int id, const ur::presentation::CounterPose &pose)
{
    m_items[static_cast<std::size_t>(id)].pose = pose;
    emit dataChanged(index(id), index(id), {XRole, YRole, ZRole, RotationRole, ScaleRole, GroundRole});
}

void CounterModel::notifyAllChanged()
{
    emit dataChanged(index(0), index(static_cast<int>(m_items.size()) - 1));
}

// --- MatchController ---

MatchController::MatchController(QObject *parent)
    : QObject(parent)
    , m_rng(std::random_device{}())
{
    buildBoardSquares();
    loadSettings();
    if (qEnvironmentVariableIsSet("UR_SMOKE_TEST")) {
        m_graphicsQuality = 0;
        m_diceCameraMode = DiceCamOff;
        m_environmentSetting = EnvCourtyardUr;
    }
    m_counters.setExitStep(m_rules.exit_step());
    m_pos = ur::initial_position(ur::Side::lower, m_rules);
    const auto lowerPreview = (m_rules.dice_count == 3)
        ? ur::DiceRoll::from_pattern(0b010)
        : ur::DiceRoll::from_pattern(0b0101);
    const auto upperPreview = (m_rules.dice_count == 3)
        ? ur::DiceRoll::from_pattern(0b101)
        : ur::DiceRoll::from_pattern(0b1010);
    m_lastRoll = lowerPreview;
    m_diceSims[ur::side_index(ur::Side::lower)].prepare_throw(
        lowerPreview, 1928, ur::Side::lower, m_rules.dice_count);
    m_diceSims[ur::side_index(ur::Side::upper)].prepare_throw(
        upperPreview, 1929, ur::Side::upper, m_rules.dice_count);
    m_activeDiceSide = ur::Side::lower;
    syncCountersFromPosition();
    updateDicePoses(1.0f, 1.0f);
    checkSavedMatchExists();
    updateStatusHeadline();
}

void MatchController::buildBoardSquares()
{
    m_boardSquares.clear();
    for (auto side : {ur::Side::upper, ur::Side::lower}) {
        const auto r = ur::route(side);
        for (std::size_t i = 0; i < r.size(); ++i) {
            const auto sq = r[i];
            if (side == ur::Side::lower && sq.row == 1)
                continue;
            const QVector3D world = squareWorldPos(sq.column, sq.row);
            m_boardSquares.append(QVariantMap{
                {"column", sq.column},
                {"row", sq.row},
                {"rosette", sq.rosette},
                {"centralRosette", sq.column == 3 && sq.row == 1},
                {"x", world.x()},
                {"y", world.y()},
                {"z", world.z()},
            });
        }
    }
}

QVector3D MatchController::squareWorldPos(int column, int row) const
{
    const int c = std::clamp(column, 0, 7);
    const int r = std::clamp(row, 0, 2);
    return QVector3D(kColX[static_cast<std::size_t>(c)], kBoardTopY,
                     kRowZ[static_cast<std::size_t>(r)]);
}

QVector3D MatchController::exitBeaconWorldPos(int sideIdx) const
{
    const bool isLower = (sideIdx == static_cast<int>(ur::side_index(ur::Side::lower)));
    return QVector3D(93.25f, kBoardTopY, isLower ? 68.0f : -68.0f);
}

QVector3D MatchController::counterWorldPos(ur::Side side, int step, int slot) const
{
    const float zSign = (side == ur::Side::lower) ? 1.0f : -1.0f;
    const std::size_t s = static_cast<std::size_t>(std::clamp(slot, 0, 6));
    if (step <= 0) {
        const auto [rx, rz] = kReserveOffsets[s];
        return QVector3D(rx, 0.0f, rz * zSign);
    }
    if (step >= m_rules.exit_step()) {
        // Three short stacks, filled in arrival order. The bevelled discs are 4.84 mm tall.
        return QVector3D(93.25f + 26 * (s % 3), 4.85f * (s / 3), 103 * zSign);
    }
    const auto sq = ur::step_to_square(side, step, m_rules);
    if (!sq)
        return QVector3D(0.0f, kBoardTopY, 0.0f);
    return squareWorldPos(sq->column, sq->row);
}

void MatchController::syncCountersFromPosition()
{
    auto &items = m_counters.items();
    for (auto side : {ur::Side::lower, ur::Side::upper}) {
        const int base = (side == ur::Side::lower) ? 0 : 7;
        const std::size_t idx = ur::side_index(side);

        std::vector<int> steps;
        steps.reserve(7);
        for (int i = 0; i < m_pos.reserve[idx]; ++i)
            steps.push_back(0);
        for (int st = 1; st <= m_rules.route_length; ++st) {
            if (m_pos.has_piece(side, st))
                steps.push_back(st);
        }
        for (int i = 0; i < m_pos.finished[idx]; ++i)
            steps.push_back(m_rules.exit_step());

        for (int slot = 0; slot < 7; ++slot) {
            auto &item = items[static_cast<std::size_t>(base + slot)];
            item.side = side;
            item.slot = slot;
            item.step = (slot < static_cast<int>(steps.size())) ? steps[static_cast<std::size_t>(slot)] : 0;
            item.finishIndex = std::max(0, slot - (7 - m_pos.finished[idx]));
        }
    }
    refreshCounterSelectability();
}

QVariantMap MatchController::moveTarget(const ur::Move &move) const
{
    const auto target = move.finishes_piece
        ? exitBeaconWorldPos(static_cast<int>(ur::side_index(move.side)))
        : counterWorldPos(move.side, move.to, 0);
    return {{"position", target}, {"capture", move.captures},
            {"rosette", move.lands_on_rosette}, {"exit", move.finishes_piece}};
}

void MatchController::refreshCounterSelectability()
{
    auto &items = m_counters.items();
    const bool allowSelect = canSelect();

    const auto moves = allowSelect ? ur::legal_moves(m_pos, m_rules) : std::vector<ur::Move>{};
    // Reuse legal moves for pointer previews. Hover never changes the actual selection.
    for (auto &item : items) {
        item.moveTarget.clear();
        const auto move = std::find_if(moves.begin(), moves.end(), [&](const ur::Move &m) {
            return m.side == item.side && m.from == item.step;
        });
        if (move != moves.end())
            item.moveTarget = moveTarget(*move);
        item.selected = allowSelect && item.id == m_selectedPieceId;
        item.hinted = item.selected && item.step == m_hintedFrom;
        const int slot = item.step == m_rules.exit_step() ? item.finishIndex : item.slot;
        const QVector3D base = counterWorldPos(item.side, item.step, slot);
        item.pose = {base, {}, 1, base.y()};
        if (item.selected)
            item.pose.position.setY(base.y() + 3.2f);
    }
    m_counters.notifyAllChanged();
}

void MatchController::updateUserCameraAnchor(const QVector3D &pos, const QVector3D &target, float fov)
{
    m_userCamPos = pos;
    m_userCamTarget = target;
    m_userCamFov = fov;
}

void MatchController::updateDicePoses(float physicsT, float shotS)
{
    m_diceAnimProgress = std::clamp(shotS, 0.0f, 1.0f);
    const float clampedPhys = std::clamp(physicsT, 0.0f, 1.0f);
    const auto &activeSim = m_diceSims[ur::side_index(m_activeDiceSide)];
    m_diceClusterCenter = activeSim.cluster_center(clampedPhys);
    const auto cam = activeSim.sample_camera(m_diceAnimProgress);
    m_cinematicCamPos = cam.position;
    m_cinematicCamTarget = cam.target;
    m_cinematicCamFov = cam.fov;

    static const QString kSide = QStringLiteral("side");
    static const QString kIndex = QStringLiteral("index");
    static const QString kPosition = QStringLiteral("position");
    static const QString kRotation = QStringLiteral("rotation");
    static const QString kMarked = QStringLiteral("marked");
    static const QString kActive = QStringLiteral("active");
    static const QString kVisible = QStringLiteral("visible");

    const bool fullRefresh = (m_dicePoses.size() != 8) || !m_isRolling || clampedPhys == 0.0f;
    if (m_dicePoses.size() != 8)
        m_dicePoses.resize(8);

    int slot = 0;
    for (auto side : {ur::Side::upper, ur::Side::lower}) {
        const std::size_t sIdx = ur::side_index(side);
        const bool isActiveSide = (side == m_activeDiceSide);
        if (!fullRefresh && !isActiveSide) {
            slot += 4;
            continue;
        }
        const auto poses = isActiveSide ? m_diceSims[sIdx].sample(clampedPhys)
                                        : m_diceSims[sIdx].resting_poses();
        const bool activeFlag = isActiveSide && m_lastRoll.has_value();
        for (int i = 0; i < 4; ++i, ++slot) {
            const auto &p = poses[static_cast<std::size_t>(i)];
            QVariantMap entry;
            entry.insert(kSide, static_cast<int>(sIdx));
            entry.insert(kIndex, i);
            entry.insert(kPosition, p.position);
            entry.insert(kRotation, p.rotation);
            entry.insert(kMarked, p.marked);
            entry.insert(kActive, activeFlag);
            entry.insert(kVisible, i < m_rules.dice_count);
            m_dicePoses[slot] = std::move(entry);
        }
    }
    emit dicePosesChanged();
}

bool MatchController::humanTurn() const
{
    if (!m_vsComputer)
        return true;
    return m_pos.active_side == m_humanSide;
}

bool MatchController::canSelect() const
{
    return !m_inTitleScreen && !m_isRolling && !moveAnimating() && humanTurn()
        && m_pos.phase == ur::Phase::AwaitingMove;
}

bool MatchController::canRoll() const
{
    if (m_inTitleScreen || m_isRolling || moveAnimating() || !humanTurn())
        return false;
    return m_pos.phase == ur::Phase::OpeningRollOff || m_pos.phase == ur::Phase::AwaitingRoll;
}

QVariantList MatchController::lastRollDice() const
{
    QVariantList list;
    if (!m_lastRoll)
        return list;
    for (int i = 0; i < m_rules.dice_count && i < 4; ++i)
        list.append(m_lastRoll->dice[static_cast<std::size_t>(i)]);
    return list;
}

int MatchController::winnerSide() const
{
    if (!m_pos.winner)
        return -1;
    return static_cast<int>(ur::side_index(*m_pos.winner));
}

void MatchController::setRuleset(int rulesetId)
{
    const ur::Ruleset next = (rulesetId == RulesMasters) ? ur::masters_rules() : ur::finkel_rules();
    if (m_rules == next)
        return;
    m_rules = next;
    m_counters.setExitStep(m_rules.exit_step());
    if (m_inTitleScreen) {
        m_pos = ur::initial_position(ur::Side::lower, m_rules);
        const auto lowerPreview = (m_rules.dice_count == 3)
            ? ur::DiceRoll::from_pattern(0b010)
            : ur::DiceRoll::from_pattern(0b0101);
        const auto upperPreview = (m_rules.dice_count == 3)
            ? ur::DiceRoll::from_pattern(0b101)
            : ur::DiceRoll::from_pattern(0b1010);
        m_lastRoll = lowerPreview;
        m_diceSims[ur::side_index(ur::Side::lower)].prepare_throw(
            lowerPreview, 1928, ur::Side::lower, m_rules.dice_count);
        m_diceSims[ur::side_index(ur::Side::upper)].prepare_throw(
            upperPreview, 1929, ur::Side::upper, m_rules.dice_count);
        updateDicePoses(1.0f, 1.0f);
        syncCountersFromPosition();
        updateStatusHeadline();
    }
    saveSettings();
    checkSavedMatchExists();
    emit settingsChanged();
    emit stateChanged();
}

void MatchController::setDifficulty(int d)
{
    const int clamped = std::clamp(d, 0, 3);
    const auto diff = static_cast<ur::ai::Difficulty>(clamped);
    if (m_difficulty == diff)
        return;
    m_difficulty = diff;
    m_record.ai_difficulty = std::string(ur::ai::difficulty_to_string(diff));
    saveSettings();
    emit settingsChanged();
}

void MatchController::setDiceCameraMode(int mode)
{
    const int clamped = std::clamp(mode, 0, 2);
    if (m_diceCameraMode == clamped)
        return;
    m_diceCameraMode = clamped;
    saveSettings();
    emit settingsChanged();
}

void MatchController::setEnvironmentSetting(int env)
{
    const int clamped = std::clamp(env, 0, 4);
    if (m_environmentSetting == clamped)
        return;
    m_environmentSetting = clamped;
    saveSettings();
    emit settingsChanged();
}

void MatchController::setGraphicsQuality(int quality)
{
    const int clamped = std::clamp(quality, 0, 2);
    if (m_graphicsQuality == clamped)
        return;
    m_graphicsQuality = clamped;
    saveSettings();
    emit settingsChanged();
}

void MatchController::setDetailedBoardMesh(bool enabled)
{
    if (m_detailedBoardMesh == enabled)
        return;
    m_detailedBoardMesh = enabled;
    saveSettings();
    emit settingsChanged();
}

void MatchController::setWeatheredBoard(bool enabled)
{
    if (m_weatheredBoard == enabled)
        return;
    m_weatheredBoard = enabled;
    saveSettings();
    emit settingsChanged();
}

void MatchController::setSoundMuted(bool muted)
{
    if (m_sound.muted() == muted)
        return;
    m_sound.setMuted(muted);
    saveSettings();
    emit settingsChanged();
}

void MatchController::setMusicVolume(float volume)
{
    const float clamped = std::clamp(volume, 0.0f, 1.0f);
    if (std::abs(m_sound.musicVolume() - clamped) < 0.005f)
        return;
    m_sound.setMusicVolume(clamped);
    saveSettings();
    emit settingsChanged();
}

void MatchController::setEffectsVolume(float vol)
{
    const float clamped = std::clamp(vol, 0.0f, 1.0f);
    if (std::abs(m_sound.effectsVolume() - clamped) < 0.005f)
        return;
    m_sound.setEffectsVolume(clamped);
    saveSettings();
    emit settingsChanged();
}

void MatchController::setFastMoves(bool enabled)
{
    if (m_fastMoves == enabled)
        return;
    m_fastMoves = enabled;
    saveSettings();
    emit settingsChanged();
}

void MatchController::setFlipBoardTwoPlayer(bool enabled)
{
    if (m_flipBoardTwoPlayer == enabled)
        return;
    m_flipBoardTwoPlayer = enabled;
    saveSettings();
    emit settingsChanged();
}

void MatchController::setShowRouteHints(bool enabled)
{
    if (m_showRouteHints == enabled)
        return;
    m_showRouteHints = enabled;
    saveSettings();
    emit settingsChanged();
}

void MatchController::startVsComputer(int difficultyIndex)
{
    ++m_matchGeneration;
    clearAiPreview();
    resetMove();
    m_aiThinking = false;
    m_isRolling = false;
    m_cinematicActive = false;
    m_hasPendingRoll = false;

    setDifficulty(difficultyIndex);
    m_vsComputer = true;
    m_humanSide = ur::Side::lower;
    m_inTitleScreen = false;
    m_rollsInMatch = 0;

    m_counters.setExitStep(m_rules.exit_step());
    m_record = ur::MatchRecord{};
    m_record.ruleset = std::string(m_rules.id);
    m_record.mode = "vs_computer";
    m_record.ai_difficulty = std::string(ur::ai::difficulty_to_string(m_difficulty));
    m_record.human_side = m_humanSide;
    m_record.first_roller = ur::Side::lower;

    m_pos = ur::initial_position(ur::Side::lower, m_rules);
    m_sound.setCue(ur::audio::Cue::Opening);
    m_lastRoll.reset();
    m_activeDiceSide = ur::Side::lower;
    const auto lowerPreview = (m_rules.dice_count == 3)
        ? ur::DiceRoll::from_pattern(0b010)
        : ur::DiceRoll::from_pattern(0b0101);
    const auto upperPreview = (m_rules.dice_count == 3)
        ? ur::DiceRoll::from_pattern(0b101)
        : ur::DiceRoll::from_pattern(0b1010);
    m_diceSims[ur::side_index(ur::Side::lower)].prepare_throw(
        lowerPreview, 1928, ur::Side::lower, m_rules.dice_count);
    m_diceSims[ur::side_index(ur::Side::upper)].prepare_throw(
        upperPreview, 1929, ur::Side::upper, m_rules.dice_count);
    updateDicePoses(1.0f, 1.0f);
    clearSelection();
    m_hintMessage.clear();
    m_feedbackMessage = (m_rules.dice_count == 3)
        ? QStringLiteral("Cast the three dice to decide who begins the match.")
        : QStringLiteral("Cast the four dice to decide who begins the match.");
    syncCountersFromPosition();
    updateStatusHeadline();
    persistMatch();

    emit rollingChanged();
    emit stateChanged();
    emit messageChanged();
}

void MatchController::startTwoPlayers()
{
    ++m_matchGeneration;
    clearAiPreview();
    resetMove();
    m_aiThinking = false;
    m_isRolling = false;
    m_cinematicActive = false;
    m_hasPendingRoll = false;

    m_vsComputer = false;
    m_humanSide = ur::Side::lower;
    m_inTitleScreen = false;
    m_rollsInMatch = 0;

    m_counters.setExitStep(m_rules.exit_step());
    m_record = ur::MatchRecord{};
    m_record.ruleset = std::string(m_rules.id);
    m_record.mode = "two_players";
    m_record.first_roller = ur::Side::lower;

    m_pos = ur::initial_position(ur::Side::lower, m_rules);
    m_sound.setCue(ur::audio::Cue::Opening);
    m_lastRoll.reset();
    m_activeDiceSide = ur::Side::lower;
    const auto lowerPreview = (m_rules.dice_count == 3)
        ? ur::DiceRoll::from_pattern(0b010)
        : ur::DiceRoll::from_pattern(0b0101);
    const auto upperPreview = (m_rules.dice_count == 3)
        ? ur::DiceRoll::from_pattern(0b101)
        : ur::DiceRoll::from_pattern(0b1010);
    m_diceSims[ur::side_index(ur::Side::lower)].prepare_throw(
        lowerPreview, 1928, ur::Side::lower, m_rules.dice_count);
    m_diceSims[ur::side_index(ur::Side::upper)].prepare_throw(
        upperPreview, 1929, ur::Side::upper, m_rules.dice_count);
    updateDicePoses(1.0f, 1.0f);
    clearSelection();
    m_hintMessage.clear();
    m_feedbackMessage = QStringLiteral("Opening throw: Light Shell casts first to decide who begins.");
    syncCountersFromPosition();
    updateStatusHeadline();
    persistMatch();

    emit rollingChanged();
    emit stateChanged();
    emit messageChanged();
}

void MatchController::resumeSavedMatch()
{
    QFile file(saveFilePath());
    if (!file.open(QIODevice::ReadOnly)) {
        checkSavedMatchExists();
        return;
    }
    const QByteArray bytes = file.readAll();
    std::string err;
    auto parsed = ur::deserialize_match_json(std::string_view(bytes.constData(),
                                                              static_cast<std::size_t>(bytes.size())),
                                             &err);
    if (!parsed) {
        setFeedback(QStringLiteral("Saved match could not be read."));
        clearSavedMatch();
        return;
    }
    const auto savedRules = ur::ruleset_from_id(parsed->ruleset);
    if (!savedRules) {
        setFeedback(QStringLiteral("Saved match uses an unsupported ruleset."));
        clearSavedMatch();
        return;
    }
    auto replayed = ur::replay_match(*parsed, *savedRules);
    if (!replayed.ok) {
        setFeedback(QStringLiteral("Saved match was inconsistent and could not be resumed."));
        clearSavedMatch();
        return;
    }

    ++m_matchGeneration;
    clearAiPreview();
    resetMove();
    m_aiThinking = false;
    m_isRolling = false;
    m_cinematicActive = false;
    m_hasPendingRoll = false;

    m_rules = *savedRules;
    m_counters.setExitStep(m_rules.exit_step());
    saveSettings();
    m_record = *parsed;
    m_pos = replayed.final_position;
    m_sound.setCue(ur::audio::matchCue(m_pos));
    m_vsComputer = (m_record.mode == "vs_computer");
    m_humanSide = m_record.human_side;
    if (auto diff = ur::ai::difficulty_from_string(m_record.ai_difficulty))
        m_difficulty = *diff;
    m_inTitleScreen = false;
    m_rollsInMatch = static_cast<int>(m_record.actions.size());

    // Restore each side's resting dice pose from the recorded history.
    std::array<std::optional<ur::DiceRoll>, 2> lastRollBySide{};
    std::array<std::size_t, 2> lastRollStep{};
    std::optional<ur::Side> lastRoller{};
    ur::Position cursor = m_record.skip_opening_roll_off
        ? ur::starting_position(m_record.first_roller, m_rules)
        : ur::initial_position(m_record.first_roller, m_rules);
    for (std::size_t i = 0; i < m_record.actions.size(); ++i) {
        const auto &act = m_record.actions[i];
        if (act.kind == ur::ActionKind::Roll) {
            const ur::Side roller = cursor.active_side;
            const auto r = ur::DiceRoll::from_pattern(act.roll_pattern);
            lastRollBySide[ur::side_index(roller)] = r;
            lastRollStep[ur::side_index(roller)] = i;
            lastRoller = roller;
            cursor = ur::apply_roll(cursor, r, m_rules).next;
        } else {
            ur::Move m;
            m.side = cursor.active_side;
            m.from = act.from;
            m.to = act.to;
            cursor = ur::apply_move(cursor, m, m_rules).next;
        }
    }
    for (auto side : {ur::Side::upper, ur::Side::lower}) {
        const std::size_t sIdx = ur::side_index(side);
        if (lastRollBySide[sIdx]) {
            m_diceSims[sIdx].prepare_throw(*lastRollBySide[sIdx], 9917 + lastRollStep[sIdx],
                                           side, m_rules.dice_count);
        } else {
            const auto preview = (m_rules.dice_count == 3)
                ? ((side == ur::Side::lower) ? ur::DiceRoll::from_pattern(0b010)
                                             : ur::DiceRoll::from_pattern(0b101))
                : ((side == ur::Side::lower) ? ur::DiceRoll::from_pattern(0b0101)
                                             : ur::DiceRoll::from_pattern(0b1010));
            m_diceSims[sIdx].prepare_throw(preview, 1928 + sIdx, side, m_rules.dice_count);
        }
    }
    m_activeDiceSide = lastRoller.value_or(m_pos.active_side);
    m_lastRoll = m_pos.current_roll;
    if (!m_lastRoll && lastRoller)
        m_lastRoll = lastRollBySide[ur::side_index(*lastRoller)];
    updateDicePoses(1.0f, 1.0f);

    clearSelection();
    m_hintMessage.clear();
    m_feedbackMessage = QStringLiteral("Match resumed from saved table.");
    syncCountersFromPosition();
    updateStatusHeadline();

    emit settingsChanged();
    emit rollingChanged();
    emit stateChanged();
    emit messageChanged();

    scheduleAiIfNeeded();
}

void MatchController::returnToTitle()
{
    ++m_matchGeneration;
    clearAiPreview();
    m_aiThinking = false;
    m_inTitleScreen = true;
    if (m_isRolling)
        skipDiceAnimation();
    skipMoveAnimation();
    m_sound.setCue(ur::audio::Cue::Courtyard);
    clearSelection();
    checkSavedMatchExists();
    refreshCounterSelectability();
    emit stateChanged();
}

void MatchController::enterInspectFromTitle()
{
    m_inTitleScreen = false;
    emit stateChanged();
}

void MatchController::rollDice()
{
    if (m_inTitleScreen || m_isRolling || moveAnimating())
        return;
    if (m_pos.phase != ur::Phase::OpeningRollOff && m_pos.phase != ur::Phase::AwaitingRoll)
        return;

    clearSelection();
    m_hintMessage.clear();
    m_hintedFrom = -1;

    // Record the independent dice BEFORE animation begins!
    const ur::DiceRoll roll = ur::DiceRoll::random(m_rng, m_rules);
    const ur::Side roller = m_pos.active_side;
    const auto stepRes = ur::apply_roll(m_pos, roll, m_rules);
    if (!stepRes.ok)
        return;

    m_record.actions.push_back(ur::RecordedAction::make_roll(roll));
    persistMatch();

    m_lastRoll = roll;
    m_pendingRollResult = stepRes;
    m_hasPendingRoll = true;
    ++m_rollsInMatch;

    const std::uint64_t seed = m_rng();
    m_activeDiceSide = roller;
    auto &sim = m_diceSims[ur::side_index(roller)];
    sim.prepare_throw(roll, seed, roller, m_rules.dice_count);
    sim.prepare_camera(m_userCamPos, m_userCamTarget, m_userCamFov);
    m_pendingImpacts = sim.impact_events();
    m_nextImpactIndex = 0;
    m_sound.playDiceToss(sim.cluster_center(0.0f).x());

    const bool computerRoll = m_vsComputer && roller != m_humanSide;
    const bool wantCinematic = !computerRoll
        && (m_diceCameraMode == DiceCamEveryRoll
            || (m_diceCameraMode == DiceCamFirstRoll && m_rollsInMatch == 1));

    m_isRolling = true;
    m_cinematicActive = wantCinematic;
    // Luxurious, readable stone-weight throw: 3.45s VSync golf-orbit shot, 2.45s fixed camera.
    m_diceAnimDurationSec = wantCinematic ? 3.45f : 2.45f;
    m_diceElapsedSec = 0.0f;
    updateDicePoses(0.0f, 0.0f);

    m_feedbackMessage = QStringLiteral("%1 casts the dice...").arg(sideName(roller));
    emit rollingChanged();
    emit stateChanged();
    emit messageChanged();
}

void MatchController::stepDiceFrame(float dtSeconds)
{
    if (!m_isRolling)
        return;
    // Keep the roll on time below 20 fps. Only discard stalls such as a window drag.
    const float dt = std::clamp(dtSeconds, 0.0f, 0.15f);
    m_diceElapsedSec += dt;
    const float shotS = std::clamp(m_diceElapsedSec / std::max(0.05f, m_diceAnimDurationSec),
                                   0.0f, 1.0f);
    // Dice launch shortly after orbit ease-in begins (0.04) and settle around 0.72 (~2.48s),
    // leaving a calm ~0.95s hold + orbit deceleration & ease-out return.
    const float physStart = m_cinematicActive ? 0.04f : 0.0f;
    const float physEnd = m_cinematicActive ? 0.72f : 0.76f;
    const float physicsT = std::clamp((shotS - physStart) / std::max(0.001f, physEnd - physStart),
                                      0.0f, 1.0f);

    while (m_nextImpactIndex < m_pendingImpacts.size()
           && physicsT >= m_pendingImpacts[m_nextImpactIndex].physics_t) {
        const auto &ev = m_pendingImpacts[m_nextImpactIndex++];
        if (ev.is_clink)
            m_sound.playDiceClink(ev.intensity, ev.world_x);
        else
            m_sound.playDiceImpact(ev.intensity, ev.world_x, ev.pitch_scale, ev.is_rock,
                                   kDiceAcoustics[m_environmentSetting]);
    }

    updateDicePoses(physicsT, shotS);

    if (shotS >= 1.0f)
        finishRollAnimation();
}

void MatchController::skipDiceAnimation()
{
    if (!m_isRolling)
        return;
    updateDicePoses(1.0f, 1.0f);
    finishRollAnimation();
}

void MatchController::finishRollAnimation()
{
    m_isRolling = false;
    m_cinematicActive = false;

    if (!m_hasPendingRoll) {
        emit rollingChanged();
        return;
    }

    const ur::StepResult res = m_pendingRollResult;
    m_hasPendingRoll = false;
    m_pos = res.next;
    m_sound.setCue(ur::audio::matchCue(m_pos));

    // Interpret turn events into clear player-facing feedback.
    QString msg;
    for (const auto &ev : res.events) {
        const int rollVal = ev.roll.total(m_rules);
        const bool allBlankFour = m_rules.zero_rolls_four && ev.roll.total() == 0;
        switch (ev.kind) {
        case ur::EventKind::OpeningRolled:
            msg = allBlankFour
                ? QStringLiteral("%1 rolled 4 (all blank).").arg(sideName(ev.side))
                : QStringLiteral("%1 rolled %2.").arg(sideName(ev.side)).arg(rollVal);
            break;
        case ur::EventKind::OpeningTied:
            msg = QStringLiteral("Both sides rolled %1 — tied! Reroll to decide who starts.")
                      .arg(rollVal);
            break;
        case ur::EventKind::OpeningDecided:
            msg = QStringLiteral("%1 wins the opening throw and rolls afresh for the first turn.")
                      .arg(sideName(ev.side));
            break;
        case ur::EventKind::DiceRolled:
            msg = allBlankFour
                ? QStringLiteral("%1 rolled 4 (all blank).").arg(sideName(ev.side))
                : QStringLiteral("%1 rolled %2.").arg(sideName(ev.side)).arg(rollVal);
            break;
        case ur::EventKind::TurnPassed:
            if (rollVal == 0) {
                msg = QStringLiteral("%1 rolled 0 and passes the turn.").arg(sideName(ev.side));
            } else {
                msg = QStringLiteral("%1 rolled %2, with no legal move — turn passes.")
                          .arg(sideName(ev.side))
                          .arg(rollVal);
            }
            break;
        default:
            break;
        }
    }

    m_feedbackMessage = msg;
    refreshCounterSelectability();
    updateStatusHeadline();

    emit rollingChanged();
    emit stateChanged();
    emit messageChanged();

    // If only one legal move exists for a human player? Still let them click/confirm (or Space)
    // so they always feel in control of their move!
    scheduleAiIfNeeded();
}

void MatchController::selectCounterById(int pieceId)
{
    if (m_isRolling) {
        skipDiceAnimation();
        return;
    }
    if (pieceId < 0 || pieceId >= 14)
        return;
    const auto &item = m_counters.items()[static_cast<std::size_t>(pieceId)];
    if (!canSelect()) {
        if (canRoll())
            setFeedback(QStringLiteral("Roll the dice first before choosing a counter."));
        return;
    }

    // Clicking an opponent's counter on the board:
    // 1) If it sits on our currently previewed capture destination, confirm the capture immediately!
    // 2) If it can be legally captured by one of our counters, select & preview that capture!
    // 3) If it sits on the protected central rosette, explain why it cannot be captured.
    if (item.side != m_pos.active_side) {
        const int myStep = m_rules.opponent_step(item.step);
        if (myStep > 0) {
            if (m_selectedFrom >= 0 && m_previewCapture && m_previewTo == myStep) {
                confirmSelectedMove();
                return;
            }
            for (const auto &m : ur::legal_moves(m_pos, m_rules)) {
                if (m.captures && m.to == myStep) {
                    selectOrigin(m.from);
                    return;
                }
            }
            if (m_rules.is_safe_rosette(myStep)) {
                m_sound.playBlocked(item.pose.position.x());
                setFeedback(QStringLiteral("The central flower protects that counter from capture."));
                return;
            }
        }
        setFeedback(QStringLiteral("It is %1's turn to move.").arg(sideName(m_pos.active_side)));
        return;
    }

    if (item.step >= m_rules.exit_step()) {
        setFeedback(QStringLiteral("This counter has already left the board."));
        return;
    }
    previewOrigin(item.step, pieceId);
}

bool MatchController::doubleClickCounterById(int pieceId)
{
    if (!canSelect() || pieceId < 0 || pieceId >= 14)
        return false;
    const auto &item = m_counters.items()[static_cast<std::size_t>(pieceId)];
    if (item.side != m_pos.active_side)
        return false;
    for (const auto &m : ur::legal_moves(m_pos, m_rules)) {
        if (m.from == item.step) {
            m_selectedPieceId = pieceId;
            commitMove(m);
            return true;
        }
    }
    return false;
}

bool MatchController::doubleClickSquare(int column, int row)
{
    if (!canSelect())
        return false;
    const auto stepOpt = ur::square_to_step(m_pos.active_side, column, row, m_rules);
    if (!stepOpt)
        return false;
    const int pieceId = findCounter(m_pos.active_side, *stepOpt);
    return pieceId >= 0 && doubleClickCounterById(pieceId);
}

int MatchController::findCounter(ur::Side side, int step) const
{
    for (const auto &item : m_counters.items()) {
        if (item.side == side && item.step == step)
            return item.id;
    }
    return -1;
}

void MatchController::selectOrigin(int fromStep)
{
    previewOrigin(fromStep, -1);
}

void MatchController::previewOrigin(int fromStep, int pieceId)
{
    if (m_isRolling) {
        skipDiceAnimation();
        return;
    }
    if (!canSelect() || !m_pos.current_roll)
        return;

    // Clicking the already-selected piece cancels the selection instead of confirming.
    if (m_selectedFrom == fromStep && m_previewTo >= 1
        && (pieceId < 0 || pieceId == m_selectedPieceId)) {
        clearSelection();
        return;
    }

    const auto reason = ur::check_move_origin(m_pos, fromStep, m_rules);
    if (reason != ur::BlockedReason::None) {
        m_sound.playBlocked(0.0f);
        setFeedback(blockedReasonText(reason, fromStep));
        return;
    }

    m_selectedPieceId = pieceId >= 0 ? pieceId : findCounter(m_pos.active_side, fromStep);
    if (m_selectedPieceId < 0)
        return;
    m_sound.playCounterSelect(m_counters.items()[m_selectedPieceId].pose.position.x());

    const int roll = m_pos.current_roll->total(m_rules);
    const int toStep = fromStep + roll;
    const ur::Side side = m_pos.active_side;
    const ur::Side opp = ur::opponent(side);
    const int oppTo = (toStep < m_rules.exit_step()) ? m_rules.opponent_step(toStep) : 0;

    m_selectedFrom = fromStep;
    m_previewTo = toStep;
    m_previewCapture = oppTo > 0 && m_pos.has_piece(opp, oppTo);
    m_previewRosette = (toStep < m_rules.exit_step()) && m_rules.is_rosette(toStep);

    if (toStep == m_rules.exit_step()) {
        m_previewDestPos = exitBeaconWorldPos(static_cast<int>(ur::side_index(side)));
        m_previewLabel = QStringLiteral("Bear off counter from square %1 (exact %2)")
                             .arg(fromStep)
                             .arg(roll);
    } else {
        const auto sq = ur::step_to_square(side, toStep, m_rules);
        m_previewDestPos = sq ? squareWorldPos(sq->column, sq->row) : QVector3D();
        QString desc = (fromStep == 0)
            ? QStringLiteral("Enter on square %1").arg(toStep)
            : QStringLiteral("Move %1 → %2").arg(fromStep).arg(toStep);
        if (m_previewCapture)
            desc += QStringLiteral(" · Captures %1").arg(sideName(opp));
        if (m_rules.is_safe_rosette(toStep))
            desc += QStringLiteral(" · Central Flower (Safe & Roll Again)");
        else if (m_previewRosette)
            desc += QStringLiteral(" · Flower (Roll Again)");
        m_previewLabel = desc;
    }

    // Trace every intermediate square along the route for visual clarity.
    QVariantList path;
    const int startStep = std::max(1, fromStep + 1);
    const int endStep = std::min(m_rules.route_length, toStep);
    for (int s = startStep; s <= endStep; ++s) {
        if (auto sq = ur::step_to_square(side, s, m_rules)) {
            const QVector3D wp = squareWorldPos(sq->column, sq->row);
            path.append(QVariantMap{
                {"step", s},
                {"x", wp.x()},
                {"y", wp.y()},
                {"z", wp.z()},
                {"isDestination", s == toStep},
            });
        }
    }
    m_previewPath = path;
    m_feedbackMessage = (toStep == m_rules.exit_step())
        ? m_previewLabel + QStringLiteral(" — double-click counter, click exit, or press Space to confirm.")
        : m_previewLabel + QStringLiteral(" — double-click counter, click destination, or press Space to confirm.");

    refreshCounterSelectability();
    emit selectionChanged();
    emit messageChanged();
}

void MatchController::clickSquare(int column, int row)
{
    if (m_isRolling) {
        skipDiceAnimation();
        return;
    }
    if (!canSelect())
        return;

    const ur::Side side = m_pos.active_side;
    const auto stepOpt = ur::square_to_step(side, column, row, m_rules);
    if (!stepOpt)
        return;
    const int clickedStep = *stepOpt;

    // Confirm if clicking the currently previewed destination square!
    if (m_selectedFrom >= 0 && m_previewTo == clickedStep) {
        confirmSelectedMove();
        return;
    }

    // Otherwise, if our own counter sits on this square, select it.
    if (m_pos.has_piece(side, clickedStep)) {
        selectOrigin(clickedStep);
        return;
    }

    // Convenience: if clicking an empty square (or capturable opponent) that is the unique
    // legal destination of one move, select that origin directly (and preview it).
    const auto moves = ur::legal_moves(m_pos, m_rules);
    for (const auto &m : moves) {
        if (m.to == clickedStep) {
            selectOrigin(m.from);
            return;
        }
    }

    // Helpful feedback if clicking the opponent's piece on the protected central rosette.
    if (m_rules.is_safe_rosette(clickedStep) && m_pos.has_piece(ur::opponent(side), clickedStep)) {
        setFeedback(QStringLiteral("The central flower protects that counter from capture."));
    }
}

void MatchController::clickExitBeacon(int sideIdx)
{
    if (!canSelect())
        return;
    if (sideIdx != static_cast<int>(ur::side_index(m_pos.active_side)))
        return;
    if (m_selectedFrom >= 0 && m_previewTo == m_rules.exit_step()) {
        confirmSelectedMove();
        return;
    }
    // Or select the piece that can bear off on this roll.
    for (const auto &m : ur::legal_moves(m_pos, m_rules)) {
        if (m.finishes_piece) {
            selectOrigin(m.from);
            return;
        }
    }
}

void MatchController::confirmSelectedMove()
{
    if (m_selectedFrom < 0 || !canSelect())
        return;

    for (const auto &m : ur::legal_moves(m_pos, m_rules)) {
        if (m.from == m_selectedFrom) {
            commitMove(m);
            return;
        }
    }
}

void MatchController::clearSelection()
{
    if (m_selectedFrom == -1 && m_previewTo == -1 && m_previewPath.isEmpty())
        return;
    m_selectedPieceId = -1;
    m_selectedFrom = -1;
    m_previewTo = -1;
    m_previewCapture = false;
    m_previewRosette = false;
    m_previewLabel.clear();
    m_previewPath.clear();
    refreshCounterSelectability();
    emit selectionChanged();
}

void MatchController::cycleSelection(int delta)
{
    if (!canSelect())
        return;
    const auto moves = ur::legal_moves(m_pos, m_rules);
    if (moves.empty())
        return;

    int cur = -1;
    for (int i = 0; i < static_cast<int>(moves.size()); ++i) {
        if (moves[static_cast<std::size_t>(i)].from == m_selectedFrom) {
            cur = i;
            break;
        }
    }
    const int n = static_cast<int>(moves.size());
    const int next = (cur < 0) ? 0 : ((cur + delta) % n + n) % n;
    m_selectedFrom = -1; // Keep a sole legal move selected instead of toggling it off.
    selectOrigin(moves[static_cast<std::size_t>(next)].from);
}

void MatchController::selectLegalMoveIndex(int idx)
{
    if (!canSelect())
        return;
    const auto moves = ur::legal_moves(m_pos, m_rules);
    if (idx < 0 || idx >= static_cast<int>(moves.size()))
        return;
    selectOrigin(moves[static_cast<std::size_t>(idx)].from);
}

void MatchController::requestHint()
{
    if (moveAnimating())
        return;
    if (!canSelect()) {
        setFeedback(QStringLiteral("Roll the dice first to ask for move advice."));
        return;
    }
    const auto exp = ur::ai::explain_move(m_pos, ur::ai::Difficulty::Scribe, m_rules);
    m_hintMessage = QString::fromStdString(exp.summary);
    if (exp.recommended) {
        m_hintedFrom = exp.recommended->from;
        m_selectedFrom = -1; // Keep the recommended move selected instead of toggling it off.
        selectOrigin(exp.recommended->from);
    }
    emit messageChanged();
}

void MatchController::resetMove()
{
    m_pendingMove.reset();
    m_lastMovePath.clear();
    m_captureOffset = {};
    emit captureOffsetChanged();
}

void MatchController::commitMove(const ur::Move &move)
{
    if (moveAnimating())
        return;
    const auto res = ur::apply_move(m_pos, move, m_rules);
    if (!res.ok)
        return;

    const int id = m_selectedPieceId >= 0 ? m_selectedPieceId : findCounter(move.side, move.from);
    const auto other = ur::opponent(move.side);
    const int oppVictimStep = move.captures ? m_rules.opponent_step(move.to) : 0;
    const int victim = (move.captures && oppVictimStep > 0) ? findCounter(other, oppVictimStep) : -1;
    if (id < 0 || (move.captures && victim < 0))
        return;

    const auto &items = m_counters.items();
    const auto &piece = items[id];
    const auto origin = counterWorldPos(move.side, move.from, piece.slot);
    std::optional<QVector3D> reserve;
    if (move.captures)
        reserve = counterWorldPos(other, 0, items[victim].slot);

    using ur::presentation::CounterMotion;
    std::vector<CounterMotion::Stop> route{{origin}};
    m_lastMovePath.clear();
    for (int step = move.from + 1; step <= move.to; ++step) {
        const auto at = counterWorldPos(move.side, step, m_pos.finished[ur::side_index(move.side)]);
        const int oppStep = m_rules.opponent_step(step);
        const bool occupied = m_pos.has_piece(move.side, step)
            || (oppStep > 0 && m_pos.has_piece(other, oppStep));
        route.push_back({at, occupied});
        m_lastMovePath.append(QVariantMap{{"pieceId", id}, {"step", step},
                                          {"x", at.x()}, {"y", at.y()}, {"z", at.z()}});
    }

    const float rate = m_fastMoves ? 1.75f : 1.0f;
    m_pendingMove = PendingMove{move, res.next, id, victim,
        CounterMotion(std::move(route), piece.pose.position.y() - origin.y(), reserve, m_fastMoves), rate};

    // Save the decision now. Keep the visible turn and scores until both counters have landed.
    m_record.actions.push_back(ur::RecordedAction::make_move(move.from, move.to));
    if (res.next.phase == ur::Phase::Finished)
        clearSavedMatch();
    else
        persistMatch();

    m_hintedFrom = -1;
    m_hintMessage.clear();
    m_selectedPieceId = -1;
    m_selectedFrom = -1;
    m_previewTo = -1;
    m_previewCapture = false;
    m_previewRosette = false;
    m_previewLabel.clear();
    m_previewPath.clear();

    m_sound.playCounterSlide(origin.x());
    refreshCounterSelectability();
    m_counters.setPose(id, m_pendingMove->track.mover(0));
    m_feedbackMessage = move.captures ? QStringLiteral("Capturing on square %1").arg(move.to)
                        : move.finishes_piece ? QStringLiteral("Bringing a counter home")
                        : QStringLiteral("Moving to square %1").arg(move.to);
    emit selectionChanged();
    emit stateChanged();
    emit messageChanged();
}

void MatchController::stepMoveFrame(float dtSeconds)
{
    if (!m_pendingMove || dtSeconds <= 0)
        return;
    auto &pending = *m_pendingMove;
    const auto &track = pending.track;
    const auto &move = pending.move;
    const float before = pending.elapsedMs;
    const float now = before + dtSeconds * 1000 * pending.rate;
    pending.elapsedMs = now;
    const auto crossed = [before, now](float time) { return before < time && now >= time; };

    const auto attacker = track.mover(now);
    m_counters.setPose(pending.pieceId, attacker);
    if (move.captures) {
        const auto victim = track.captured(now);
        m_counters.setPose(pending.victimId, victim);
        if (crossed(track.contactMs()))
            m_sound.playCounterKnock(victim.position.x());
        if (crossed(track.returnMs()))
            m_sound.playCounterReturn(victim.position.x());
        const auto offset = track.impulse(now);
        if (offset != m_captureOffset) {
            m_captureOffset = offset;
            emit captureOffsetChanged();
        }
    }
    if (crossed(track.arrivalMs())) {
        m_sound.playCounterPlace(attacker.position.x(), move.lands_on_rosette, move.finishes_piece);
        if (move.lands_on_rosette) {
            m_rosettePulseStep = move.to;
            m_rosettePulseSide = static_cast<int>(ur::side_index(move.side));
            emit rosettePulseChanged();
        }
    }
    if (now >= track.durationMs())
        finishMove();
}

void MatchController::skipMoveAnimation()
{
    if (!m_pendingMove)
        return;
    const auto &pending = *m_pendingMove;
    const auto &move = pending.move;
    if (pending.elapsedMs < pending.track.arrivalMs() && !m_inTitleScreen) {
        const auto at = pending.track.mover(pending.track.durationMs()).position;
        m_sound.playCounterPlace(at.x(), move.lands_on_rosette, move.finishes_piece);
    }
    finishMove();
}

void MatchController::finishMove()
{
    const auto move = m_pendingMove->move;
    const auto mover = move.side;
    auto &items = m_counters.items();
    auto &piece = items[m_pendingMove->pieceId];
    piece.step = move.to;
    if (move.finishes_piece)
        piece.finishIndex = m_pos.finished[ur::side_index(mover)];
    if (move.captures)
        items[m_pendingMove->victimId].step = 0;

    m_pos = m_pendingMove->next;
    m_pendingMove.reset();
    if (!m_captureOffset.isNull()) {
        m_captureOffset = {};
        emit captureOffsetChanged();
    }
    m_sound.setCue(ur::audio::matchCue(m_pos));

    QString msg;
    if (m_pos.phase == ur::Phase::Finished && m_pos.winner) {
        const QString winner = (*m_pos.winner == ur::Side::lower)
            ? QStringLiteral("Light Shell")
            : QStringLiteral("Dark Shale");
        msg = QStringLiteral("%1 brings all seven counters home and wins the match!").arg(winner);
    } else if (move.captures && move.lands_on_rosette) {
        msg = QStringLiteral("%1 captures on square %2 and lands on a flower — roll again!")
                  .arg(sideName(mover))
                  .arg(move.to);
    } else if (move.captures) {
        msg = QStringLiteral("%1 captures %2 on square %3!")
                  .arg(sideName(mover), sideName(ur::opponent(mover)))
                  .arg(move.to);
    } else if (move.finishes_piece) {
        msg = QStringLiteral("%1 brings a counter home (%2 of 7).")
                  .arg(sideName(mover))
                  .arg(m_pos.finished[ur::side_index(mover)]);
    } else if (move.lands_on_rosette) {
        msg = QStringLiteral("%1 lands on a flower — extra throw!").arg(sideName(mover));
    } else if (move.from == 0) {
        msg = QStringLiteral("%1 enters a counter on square %2.").arg(sideName(mover)).arg(move.to);
    } else {
        msg = QStringLiteral("%1 moves from square %2 to %3.")
                  .arg(sideName(mover))
                  .arg(move.from)
                  .arg(move.to);
    }

    m_feedbackMessage = msg;
    refreshCounterSelectability();
    updateStatusHeadline();

    emit selectionChanged();
    emit stateChanged();
    emit messageChanged();

    scheduleAiIfNeeded();
}

void MatchController::scheduleAiIfNeeded()
{
    if (m_inTitleScreen || !m_vsComputer || m_isRolling || moveAnimating() || m_pos.phase == ur::Phase::Finished)
        return;
    if (m_pos.active_side == m_humanSide)
        return;

    const int gen = m_matchGeneration;
    if (m_pos.phase == ur::Phase::OpeningRollOff || m_pos.phase == ur::Phase::AwaitingRoll) {
        QTimer::singleShot(520, this, [this, gen] {
            if (gen != m_matchGeneration || m_inTitleScreen || m_isRolling)
                return;
            if (m_pos.active_side != m_humanSide
                && (m_pos.phase == ur::Phase::OpeningRollOff
                    || m_pos.phase == ur::Phase::AwaitingRoll)) {
                rollDice();
            }
        });
    } else if (m_pos.phase == ur::Phase::AwaitingMove && !m_aiThinking) {
        runAiMoveSearch();
    }
}

void MatchController::clearAiPreview()
{
    if (!m_aiPreview.isEmpty()) {
        m_aiPreview.clear();
        emit selectionChanged();
    }
}

void MatchController::runAiMoveSearch()
{
    m_aiThinking = true;
    const int gen = m_matchGeneration;
    const ur::Position snapshot = m_pos;
    const ur::Ruleset rules = m_rules;
    ur::ai::SearchConfig cfg;
    cfg.difficulty = m_difficulty;
    cfg.time_budget = std::chrono::milliseconds(220);

    QPointer<MatchController> guard(this);
    std::thread([guard, gen, snapshot, rules, cfg]() {
        const auto decision = ur::ai::choose_move(snapshot, cfg, rules);
        QMetaObject::invokeMethod(
            guard,
            [guard, gen, decision]() {
                if (!guard || gen != guard->m_matchGeneration)
                    return;
                guard->m_aiThinking = false;
                if (guard->m_inTitleScreen || guard->m_pos.phase != ur::Phase::AwaitingMove
                    || guard->m_pos.active_side == guard->m_humanSide)
                    return;
                if (!decision.best_move)
                    return;

                // Brief visual pause so the player can read the dice before the counter moves.
                const ur::Move chosen = *decision.best_move;
                guard->m_aiPreview = guard->moveTarget(chosen);
                guard->m_aiPreview.insert("pieceId", guard->findCounter(chosen.side, chosen.from));
                emit guard->selectionChanged();
                QTimer::singleShot(520, guard, [guard, gen, chosen]() {
                    if (!guard || gen != guard->m_matchGeneration)
                        return;
                    guard->clearAiPreview();
                    if (guard->m_pos.phase == ur::Phase::AwaitingMove
                        && guard->m_pos.active_side != guard->m_humanSide) {
                        guard->commitMove(chosen);
                    }
                });
            },
            Qt::QueuedConnection);
    }).detach();
}

void MatchController::updateStatusHeadline()
{
    if (m_pos.phase == ur::Phase::Finished && m_pos.winner) {
        const QString winner = (*m_pos.winner == ur::Side::lower)
            ? QStringLiteral("Light Shell")
            : QStringLiteral("Dark Shale");
        m_statusHeadline = QStringLiteral("%1 Wins").arg(winner);
    } else if (m_pos.phase == ur::Phase::OpeningRollOff) {
        m_statusHeadline = QStringLiteral("Opening Throw · %1").arg(sideName(m_pos.active_side));
    } else if (m_pos.phase == ur::Phase::AwaitingRoll) {
        m_statusHeadline = QStringLiteral("%1 to Cast").arg(sideName(m_pos.active_side));
    } else {
        m_statusHeadline = QStringLiteral("%1 to Move (%2)")
                               .arg(sideName(m_pos.active_side))
                               .arg(m_pos.current_roll ? m_pos.current_roll->total(m_rules) : 0);
    }
}

void MatchController::setFeedback(const QString &msg)
{
    m_feedbackMessage = msg;
    emit messageChanged();
}

QString MatchController::blockedReasonText(ur::BlockedReason reason, int fromStep) const
{
    const int roll = m_pos.current_roll ? m_pos.current_roll->total(m_rules) : 0;
    const int target = fromStep + roll;
    switch (reason) {
    case ur::BlockedReason::OccupiedByFriendly:
        return QStringLiteral("Blocked: your own counter already sits on square %1.").arg(target);
    case ur::BlockedReason::ProtectedRosette:
        return QStringLiteral("Blocked: the central flower (square 8) protects the opponent's counter.");
    case ur::BlockedReason::OvershootsExit:
        return QStringLiteral("Blocked: leaving the board requires an exact %1 (you rolled %2).")
            .arg(m_rules.exit_step() - fromStep)
            .arg(roll);
    case ur::BlockedReason::RollIsZero:
        return QStringLiteral("A roll of zero cannot move a counter.");
    case ur::BlockedReason::NoPieceAtOrigin:
        return QStringLiteral("No counter available there.");
    default:
        return QStringLiteral("That move is not legal right now.");
    }
}

QString MatchController::sideName(ur::Side side) const
{
    if (m_vsComputer)
        return side == m_humanSide ? QStringLiteral("Light Shell (You)")
                                   : QStringLiteral("Dark Shale (Computer)");
    return side == ur::Side::lower ? QStringLiteral("Light Shell")
                                   : QStringLiteral("Dark Shale");
}

void MatchController::setSaveDirectory(const QString &dir)
{
    m_saveDirectoryOverride = dir;
    loadSettings();
    m_counters.setExitStep(m_rules.exit_step());
    emit settingsChanged();
    checkSavedMatchExists();
}

void MatchController::loadSettings()
{
    if (qEnvironmentVariableIsSet("UR_NO_SETTINGS"))
        return;
    std::unique_ptr<QSettings> store = m_saveDirectoryOverride.isEmpty()
        ? std::make_unique<QSettings>()
        : std::make_unique<QSettings>(m_saveDirectoryOverride + QStringLiteral("/settings.ini"),
                                      QSettings::IniFormat);

    const QString savedRulesetId = store->value(QStringLiteral("ruleset"), QStringLiteral("finkel")).toString();
    if (auto parsedRules = ur::ruleset_from_id(savedRulesetId.toStdString()))
        m_rules = *parsedRules;
    m_difficulty = static_cast<ur::ai::Difficulty>(
        std::clamp(store->value(QStringLiteral("difficulty"),
                                static_cast<int>(ur::ai::Difficulty::Apprentice)).toInt(), 0, 3));
    m_diceCameraMode = std::clamp(store->value(QStringLiteral("diceCameraMode"),
                                               static_cast<int>(DiceCamOff)).toInt(), 0, 2);
    if (store->value(QStringLiteral("reducedMotion"), false).toBool())
        m_diceCameraMode = DiceCamOff;
    m_environmentSetting = std::clamp(store->value(QStringLiteral("environmentSetting"),
                                                   static_cast<int>(EnvLamplitRoom)).toInt(), 0, 4);
    m_graphicsQuality = std::clamp(store->value(QStringLiteral("graphicsQuality"), 1).toInt(), 0, 2);
    m_detailedBoardMesh = store->value(QStringLiteral("detailedBoardMesh"), false).toBool();
    m_weatheredBoard = store->value(QStringLiteral("weatheredBoard"), true).toBool();
    m_sound.setMuted(store->value(QStringLiteral("soundMuted"), false).toBool());
    m_sound.setMusicVolume(
        std::clamp(store->value(QStringLiteral("musicVolume"), 0.45f).toFloat(), 0.0f, 1.0f));
    m_sound.setEffectsVolume(
        std::clamp(store->value(QStringLiteral("effectsVolume"), 0.82f).toFloat(), 0.0f, 1.0f));
    m_flipBoardTwoPlayer = store->value(QStringLiteral("flipBoardTwoPlayer"), true).toBool();
    m_showRouteHints = store->value(QStringLiteral("showRouteHints"), true).toBool();
    m_fastMoves = store->value(QStringLiteral("fastMoves"), false).toBool();
}

void MatchController::saveSettings() const
{
    if (qEnvironmentVariableIsSet("UR_NO_SETTINGS"))
        return;
    std::unique_ptr<QSettings> store = m_saveDirectoryOverride.isEmpty()
        ? std::make_unique<QSettings>()
        : std::make_unique<QSettings>(m_saveDirectoryOverride + QStringLiteral("/settings.ini"),
                                      QSettings::IniFormat);

    store->setValue(QStringLiteral("ruleset"), QString::fromLatin1(m_rules.id.data(),
                                                                   static_cast<qsizetype>(m_rules.id.size())));
    store->setValue(QStringLiteral("difficulty"), static_cast<int>(m_difficulty));
    store->setValue(QStringLiteral("diceCameraMode"), m_diceCameraMode);
    store->setValue(QStringLiteral("environmentSetting"), m_environmentSetting);
    store->setValue(QStringLiteral("graphicsQuality"), m_graphicsQuality);
    store->setValue(QStringLiteral("detailedBoardMesh"), m_detailedBoardMesh);
    store->setValue(QStringLiteral("weatheredBoard"), m_weatheredBoard);
    store->remove(QStringLiteral("reducedMotion"));
    store->setValue(QStringLiteral("soundMuted"), m_sound.muted());
    store->setValue(QStringLiteral("musicVolume"), m_sound.musicVolume());
    store->setValue(QStringLiteral("effectsVolume"), m_sound.effectsVolume());
    store->setValue(QStringLiteral("flipBoardTwoPlayer"), m_flipBoardTwoPlayer);
    store->setValue(QStringLiteral("showRouteHints"), m_showRouteHints);
    store->setValue(QStringLiteral("fastMoves"), m_fastMoves);
    store->sync();
}

QString MatchController::saveFilePath() const
{
    const QString dir = m_saveDirectoryOverride.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
        : m_saveDirectoryOverride;
    const QString filename = mastersRules()
        ? QStringLiteral("/autosave-masters.json")
        : QStringLiteral("/autosave.json");
    return dir + filename;
}

void MatchController::persistMatch()
{
    if (m_pos.phase == ur::Phase::Finished) {
        clearSavedMatch();
        return;
    }
    const QString path = saveFilePath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        const std::string json = ur::serialize_match_json(m_record);
        file.write(json.data(), static_cast<qint64>(json.size()));
        file.close();
        if (!m_hasSavedMatch) {
            m_hasSavedMatch = true;
            emit savedMatchChanged();
        }
    }
}

void MatchController::checkSavedMatchExists()
{
    const bool exists = QFile::exists(saveFilePath());
    if (m_hasSavedMatch != exists) {
        m_hasSavedMatch = exists;
        emit savedMatchChanged();
    }
}

void MatchController::clearSavedMatch()
{
    QFile::remove(saveFilePath());
    checkSavedMatchExists();
}
