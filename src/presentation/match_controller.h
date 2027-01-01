#pragma once

#include "ai.h"
#include "counter_motion.h"
#include "dice_physics.h"
#include "replay.h"
#include "rules.h"
#include "sound_engine.h"

#include <QAbstractListModel>
#include <QObject>
#include <QQuaternion>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QVector3D>
#include <QtQml/qqmlregistration.h>

#include <array>
#include <random>

class CounterModel : public QAbstractListModel
{
    Q_OBJECT

public:
    enum Role {
        PieceIdRole = Qt::UserRole + 1,
        SideRole,
        StepRole,
        XRole,
        YRole,
        ZRole,
        RotationRole,
        ScaleRole,
        GroundRole,
        MoveTargetRole,
        SelectedRole,
        HintedRole,
        InReserveRole,
        FinishedRole,
    };

    struct Item {
        int id{0};
        ur::Side side{ur::Side::lower};
        int slot{0}; // 0..6 stable tray slot
        int step{0}; // 0 = reserve, 1..14 = route, 15 = home
        int finishIndex{0};
        ur::presentation::CounterPose pose;
        QVariantMap moveTarget;
        bool selected{false};
        bool hinted{false};
    };

    explicit CounterModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    std::array<Item, 14> &items() { return m_items; }
    const std::array<Item, 14> &items() const { return m_items; }
    void setExitStep(int exitStep) { m_exitStep = exitStep; }
    void notifyAllChanged();
    void setPose(int id, const ur::presentation::CounterPose &pose);

private:
    std::array<Item, 14> m_items{};
    int m_exitStep{15};
};

class MatchController : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QAbstractListModel *counters READ counters CONSTANT)
    Q_PROPERTY(QVariantList boardSquares READ boardSquares CONSTANT)
    Q_PROPERTY(QVariantList dicePoses READ dicePoses NOTIFY dicePosesChanged)
    Q_PROPERTY(bool moveAnimating READ moveAnimating NOTIFY stateChanged)
    Q_PROPERTY(QVariantList lastMovePath READ lastMovePath NOTIFY stateChanged)
    Q_PROPERTY(QVector3D captureOffset READ captureOffset NOTIFY captureOffsetChanged)
    Q_PROPERTY(bool fastMoves READ fastMoves WRITE setFastMoves NOTIFY settingsChanged)
    Q_PROPERTY(QVariantList previewPath READ previewPath NOTIFY selectionChanged)

    Q_PROPERTY(bool inTitleScreen READ inTitleScreen NOTIFY stateChanged)
    Q_PROPERTY(bool hasSavedMatch READ hasSavedMatch NOTIFY savedMatchChanged)
    Q_PROPERTY(bool vsComputer READ vsComputer NOTIFY stateChanged)
    Q_PROPERTY(int ruleset READ ruleset WRITE setRuleset NOTIFY settingsChanged)
    Q_PROPERTY(bool mastersRules READ mastersRules NOTIFY settingsChanged)
    Q_PROPERTY(int diceCount READ diceCount NOTIFY settingsChanged)
    Q_PROPERTY(QString rulesetName READ rulesetName NOTIFY settingsChanged)
    Q_PROPERTY(int difficulty READ difficulty WRITE setDifficulty NOTIFY settingsChanged)
    Q_PROPERTY(int diceCameraMode READ diceCameraMode WRITE setDiceCameraMode NOTIFY settingsChanged)
    Q_PROPERTY(int environmentSetting READ environmentSetting WRITE setEnvironmentSetting NOTIFY settingsChanged)
    Q_PROPERTY(int graphicsQuality READ graphicsQuality WRITE setGraphicsQuality NOTIFY settingsChanged)
    Q_PROPERTY(bool detailedBoardMesh READ detailedBoardMesh WRITE setDetailedBoardMesh NOTIFY settingsChanged)
    Q_PROPERTY(bool weatheredBoard READ weatheredBoard WRITE setWeatheredBoard NOTIFY settingsChanged)
    Q_PROPERTY(bool reducedMotion READ reducedMotion WRITE setReducedMotion NOTIFY settingsChanged)
    Q_PROPERTY(bool soundMuted READ soundMuted WRITE setSoundMuted NOTIFY settingsChanged)
    Q_PROPERTY(float musicVolume READ musicVolume WRITE setMusicVolume NOTIFY settingsChanged)
    Q_PROPERTY(float effectsVolume READ effectsVolume WRITE setEffectsVolume NOTIFY settingsChanged)
    Q_PROPERTY(bool flipBoardTwoPlayer READ flipBoardTwoPlayer WRITE setFlipBoardTwoPlayer NOTIFY settingsChanged)
    Q_PROPERTY(bool showRouteHints READ showRouteHints WRITE setShowRouteHints NOTIFY settingsChanged)

    Q_PROPERTY(int phase READ phase NOTIFY stateChanged)
    Q_PROPERTY(int activeSide READ activeSide NOTIFY stateChanged)
    Q_PROPERTY(bool humanTurn READ humanTurn NOTIFY stateChanged)
    Q_PROPERTY(bool canRoll READ canRoll NOTIFY stateChanged)
    Q_PROPERTY(bool isRolling READ isRolling NOTIFY rollingChanged)
    Q_PROPERTY(bool cinematicCameraActive READ cinematicCameraActive NOTIFY rollingChanged)
    Q_PROPERTY(float diceAnimProgress READ diceAnimProgress NOTIFY dicePosesChanged)
    Q_PROPERTY(QVector3D diceClusterCenter READ diceClusterCenter NOTIFY dicePosesChanged)
    Q_PROPERTY(QVector3D cinematicCamPos READ cinematicCamPos NOTIFY dicePosesChanged)
    Q_PROPERTY(QVector3D cinematicCamTarget READ cinematicCamTarget NOTIFY dicePosesChanged)
    Q_PROPERTY(float cinematicCamFov READ cinematicCamFov NOTIFY dicePosesChanged)
    Q_PROPERTY(bool diceSettled READ diceSettled NOTIFY dicePosesChanged)

    Q_PROPERTY(int lastRollTotal READ lastRollTotal NOTIFY stateChanged)
    Q_PROPERTY(QVariantList lastRollDice READ lastRollDice NOTIFY stateChanged)
    Q_PROPERTY(bool hasCurrentRoll READ hasCurrentRoll NOTIFY stateChanged)

    Q_PROPERTY(int lowerReserve READ lowerReserve NOTIFY stateChanged)
    Q_PROPERTY(int lowerFinished READ lowerFinished NOTIFY stateChanged)
    Q_PROPERTY(int upperReserve READ upperReserve NOTIFY stateChanged)
    Q_PROPERTY(int upperFinished READ upperFinished NOTIFY stateChanged)
    Q_PROPERTY(int winnerSide READ winnerSide NOTIFY stateChanged) // -1 none, 0 upper, 1 lower
    Q_PROPERTY(int turnNumber READ turnNumber NOTIFY stateChanged)

    Q_PROPERTY(QVariantMap aiPreview READ aiPreview NOTIFY selectionChanged)
    Q_PROPERTY(int selectedFrom READ selectedFrom NOTIFY selectionChanged)
    Q_PROPERTY(int previewTo READ previewTo NOTIFY selectionChanged)
    Q_PROPERTY(bool previewIsExit READ previewIsExit NOTIFY selectionChanged)
    Q_PROPERTY(bool previewIsCapture READ previewIsCapture NOTIFY selectionChanged)
    Q_PROPERTY(bool previewIsRosette READ previewIsRosette NOTIFY selectionChanged)
    Q_PROPERTY(QVector3D previewDestPos READ previewDestPos NOTIFY selectionChanged)
    Q_PROPERTY(QString previewLabel READ previewLabel NOTIFY selectionChanged)

    Q_PROPERTY(QString statusHeadline READ statusHeadline NOTIFY messageChanged)
    Q_PROPERTY(QString feedbackMessage READ feedbackMessage NOTIFY messageChanged)
    Q_PROPERTY(QString hintMessage READ hintMessage NOTIFY messageChanged)
    Q_PROPERTY(int rosettePulseStep READ rosettePulseStep NOTIFY rosettePulseChanged)
    Q_PROPERTY(int rosettePulseSide READ rosettePulseSide NOTIFY rosettePulseChanged)

public:
    enum RulesetId {
        RulesFinkel = 0,
        RulesMasters = 1,
    };
    Q_ENUM(RulesetId)

    enum DiceCameraMode {
        DiceCamEveryRoll = 0,
        DiceCamFirstRoll = 1,
        DiceCamOff = 2,
    };
    Q_ENUM(DiceCameraMode)

    enum EnvironmentSetting {
        EnvCourtyardUr = 0,
        EnvRiverTerrace = 1,
        EnvWorkshopDusk = 2,
        EnvLamplitRoom = 3,
        EnvMuseumTable = 4,
    };
    Q_ENUM(EnvironmentSetting)

    explicit MatchController(QObject *parent = nullptr);

    QAbstractListModel *counters() { return &m_counters; }
    QVariantList boardSquares() const { return m_boardSquares; }
    QVariantList dicePoses() const { return m_dicePoses; }
    bool moveAnimating() const { return m_pendingMove.has_value(); }
    QVariantList lastMovePath() const { return m_lastMovePath; }
    QVector3D captureOffset() const { return m_captureOffset; }
    bool fastMoves() const { return m_fastMoves; }
    void setFastMoves(bool enabled);
    QVariantList previewPath() const { return m_previewPath; }

    bool inTitleScreen() const { return m_inTitleScreen; }
    bool hasSavedMatch() const { return m_hasSavedMatch; }
    bool vsComputer() const { return m_vsComputer; }
    int ruleset() const { return m_rules.id == "masters" ? RulesMasters : RulesFinkel; }
    bool mastersRules() const { return m_rules.id == "masters"; }
    int diceCount() const { return m_rules.dice_count; }
    QString rulesetName() const { return mastersRules() ? QStringLiteral("Masters") : QStringLiteral("Finkel"); }
    int difficulty() const { return static_cast<int>(m_difficulty); }
    int diceCameraMode() const { return m_diceCameraMode; }
    int environmentSetting() const { return m_environmentSetting; }
    int graphicsQuality() const { return m_graphicsQuality; }
    bool detailedBoardMesh() const { return m_detailedBoardMesh; }
    bool weatheredBoard() const { return m_weatheredBoard; }
    bool reducedMotion() const { return m_reducedMotion; }
    bool soundMuted() const { return m_sound.muted(); }
    float musicVolume() const { return m_sound.musicVolume(); }
    void setMusicVolume(float volume);
    float effectsVolume() const { return m_sound.effectsVolume(); }
    bool flipBoardTwoPlayer() const { return m_flipBoardTwoPlayer; }
    bool showRouteHints() const { return m_showRouteHints; }

    void setRuleset(int rulesetId);
    void setDifficulty(int d);
    void setDiceCameraMode(int mode);
    void setEnvironmentSetting(int env);
    void setGraphicsQuality(int quality);
    void setDetailedBoardMesh(bool enabled);
    void setWeatheredBoard(bool enabled);
    void setReducedMotion(bool enabled);
    void setSoundMuted(bool muted);
    void setEffectsVolume(float vol);
    void setFlipBoardTwoPlayer(bool enabled);
    void setShowRouteHints(bool enabled);

    int phase() const { return static_cast<int>(m_pos.phase); }
    int activeSide() const { return static_cast<int>(ur::side_index(m_pos.active_side)); }
    bool humanTurn() const;
    bool canRoll() const;
    bool isRolling() const { return m_isRolling; }
    bool cinematicCameraActive() const { return m_cinematicActive; }
    float diceAnimProgress() const { return m_diceAnimProgress; }
    QVector3D diceClusterCenter() const { return m_diceClusterCenter; }
    QVector3D cinematicCamPos() const { return m_cinematicCamPos; }
    QVector3D cinematicCamTarget() const { return m_cinematicCamTarget; }
    float cinematicCamFov() const { return m_cinematicCamFov; }
    bool diceSettled() const { return !m_isRolling || m_diceAnimProgress >= 0.72f; }

    int lastRollTotal() const { return m_lastRoll ? m_lastRoll->total(m_rules) : -1; }
    QVariantList lastRollDice() const;
    bool hasCurrentRoll() const { return m_lastRoll.has_value(); }

    int lowerReserve() const { return m_pos.reserve[ur::side_index(ur::Side::lower)]; }
    int lowerFinished() const { return m_pos.finished[ur::side_index(ur::Side::lower)]; }
    int upperReserve() const { return m_pos.reserve[ur::side_index(ur::Side::upper)]; }
    int upperFinished() const { return m_pos.finished[ur::side_index(ur::Side::upper)]; }
    int winnerSide() const;
    int turnNumber() const { return m_pos.turn_number; }

    QVariantMap aiPreview() const { return m_aiPreview; }
    int selectedFrom() const { return m_selectedFrom; }
    int previewTo() const { return m_previewTo; }
    bool previewIsExit() const { return m_previewTo == m_rules.exit_step(); }
    bool previewIsCapture() const { return m_previewCapture; }
    bool previewIsRosette() const { return m_previewRosette; }
    QVector3D previewDestPos() const { return m_previewDestPos; }
    QString previewLabel() const { return m_previewLabel; }

    QString statusHeadline() const { return m_statusHeadline; }
    QString feedbackMessage() const { return m_feedbackMessage; }
    QString hintMessage() const { return m_hintMessage; }
    int rosettePulseStep() const { return m_rosettePulseStep; }
    int rosettePulseSide() const { return m_rosettePulseSide; }

    // Match lifecycle
    Q_INVOKABLE void startVsComputer(int difficultyIndex);
    Q_INVOKABLE void startTwoPlayers();
    Q_INVOKABLE void resumeSavedMatch();
    Q_INVOKABLE void returnToTitle();
    Q_INVOKABLE void enterInspectFromTitle();

    // Player actions
    Q_INVOKABLE void updateUserCameraAnchor(const QVector3D &pos, const QVector3D &target, float fov);
    Q_INVOKABLE void stepMoveFrame(float dtSeconds);
    Q_INVOKABLE void skipMoveAnimation();
    Q_INVOKABLE void stepDiceFrame(float dtSeconds);
    Q_INVOKABLE void rollDice();
    Q_INVOKABLE void skipDiceAnimation();
    Q_INVOKABLE void selectCounterById(int pieceId);
    Q_INVOKABLE void selectOrigin(int fromStep);
    Q_INVOKABLE void clickSquare(int column, int row);
    Q_INVOKABLE void clickExitBeacon(int sideIdx);
    Q_INVOKABLE void confirmSelectedMove();
    Q_INVOKABLE void clearSelection();
    Q_INVOKABLE void cycleSelection(int delta);
    Q_INVOKABLE void selectLegalMoveIndex(int idx);
    Q_INVOKABLE void requestHint();

    // World coordinate helpers exposed to QML
    Q_INVOKABLE QVector3D squareWorldPos(int column, int row) const;
    Q_INVOKABLE QVector3D exitBeaconWorldPos(int sideIdx) const;

    // Override save directory (primarily for isolated tests).
    void setSaveDirectory(const QString &dir);

signals:
    void stateChanged();
    void savedMatchChanged();
    void settingsChanged();
    void rollingChanged();
    void captureOffsetChanged();
    void dicePosesChanged();
    void selectionChanged();
    void messageChanged();
    void rosettePulseChanged();

private:
    QVector3D counterWorldPos(ur::Side side, int step, int slot) const;
    void buildBoardSquares();
    void syncCountersFromPosition();
    void refreshCounterSelectability();
    void updateDicePoses(float physicsT, float shotS);
    void finishRollAnimation();
    bool canSelect() const;
    int findCounter(ur::Side side, int step) const;
    QVariantMap moveTarget(const ur::Move &move) const;
    void previewOrigin(int fromStep, int pieceId);
    void resetMove();
    void finishMove();
    void commitMove(const ur::Move &move);
    void scheduleAiIfNeeded();
    void clearAiPreview();
    void runAiMoveSearch();
    void updateStatusHeadline();
    void setFeedback(const QString &msg);
    QString blockedReasonText(ur::BlockedReason reason, int fromStep) const;
    QString sideName(ur::Side side) const;

    QString saveFilePath() const;
    void loadSettings();
    void saveSettings() const;
    void persistMatch();
    void checkSavedMatchExists();
    void clearSavedMatch();

    ur::Ruleset m_rules{ur::finkel_rules()};
    ur::Position m_pos{};
    ur::MatchRecord m_record{};
    CounterModel m_counters;
    QVariantList m_boardSquares;

    std::mt19937_64 m_rng;
    ur::audio::SoundEngine m_sound;
    std::array<ur::presentation::DiceThrowSimulation, 2> m_diceSims;
    ur::Side m_activeDiceSide{ur::Side::lower};
    std::vector<ur::presentation::DieImpactEvent> m_pendingImpacts;
    std::size_t m_nextImpactIndex{0};
    QVariantList m_dicePoses;
    QVector3D m_diceClusterCenter{10.0f, 3.88f, 84.0f};
    QVector3D m_userCamPos{32.0f, 255.0f, 255.0f};
    QVector3D m_userCamTarget{2.0f, 10.0f, 12.0f};
    float m_userCamFov{38.0f};
    QVector3D m_cinematicCamPos{32.0f, 255.0f, 255.0f};
    QVector3D m_cinematicCamTarget{2.0f, 10.0f, 12.0f};
    float m_cinematicCamFov{38.0f};
    bool m_isRolling{false};
    bool m_cinematicActive{false};
    float m_diceAnimProgress{1.0f};
    float m_diceElapsedSec{0.0f};
    float m_diceAnimDurationSec{3.45f};
    int m_rollsInMatch{0};
    std::optional<ur::DiceRoll> m_lastRoll{};
    ur::StepResult m_pendingRollResult{};
    bool m_hasPendingRoll{false};

    bool m_inTitleScreen{true};
    bool m_hasSavedMatch{false};
    bool m_vsComputer{true};
    ur::Side m_humanSide{ur::Side::lower};
    ur::ai::Difficulty m_difficulty{ur::ai::Difficulty::Apprentice};
    int m_diceCameraMode{DiceCamEveryRoll};
    int m_environmentSetting{EnvLamplitRoom};
    int m_graphicsQuality{1};
    bool m_detailedBoardMesh{false};
    bool m_weatheredBoard{true};
    bool m_reducedMotion{true};
    bool m_flipBoardTwoPlayer{true};
    bool m_showRouteHints{true};

    struct PendingMove {
        ur::Move move;
        ur::Position next;
        int pieceId;
        int victimId;
        ur::presentation::CounterMotion track;
        float rate;
        float elapsedMs{0};
    };
    std::optional<PendingMove> m_pendingMove;
    QVariantList m_lastMovePath;
    QVector3D m_captureOffset;
    bool m_fastMoves{false};
    int m_selectedPieceId{-1};
    int m_selectedFrom{-1};
    QVariantMap m_aiPreview;
    int m_previewTo{-1};
    int m_hintedFrom{-1};
    bool m_previewCapture{false};
    bool m_previewRosette{false};
    QVector3D m_previewDestPos{};
    QString m_previewLabel{};
    QVariantList m_previewPath{};

    QString m_statusHeadline{};
    QString m_feedbackMessage{};
    QString m_hintMessage{};
    int m_rosettePulseStep{-1};
    int m_rosettePulseSide{-1};
    QString m_saveDirectoryOverride{};
    int m_matchGeneration{0};
    bool m_aiThinking{false};
};
