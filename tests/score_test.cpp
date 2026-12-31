#include "score.h"

#include <cmath>
#include <iostream>

using namespace ur::audio;

namespace {
int errors = 0;
void check(bool good, const char *what)
{
    if (!good) {
        ++errors;
        std::cerr << what << '\n';
    }
}

void advance(Score &score, int frames)
{
    for (int n = 0; n < frames; ++n)
        score.nextFrame();
}
}

int main()
{
    ur::Position pos;
    check(matchCue(pos) == Cue::Opening, "Roll off");
    pos.turn_number = 14;
    check(matchCue(pos) == Cue::Crossing, "Long match without a score");
    pos.turn_number = 6;
    pos.finished = {0, 1};
    check(matchCue(pos) == Cue::Crossing, "First counter home");
    pos.finished = {5, 1};
    check(matchCue(pos) == Cue::Homeward, "Final approach");
    pos.phase = ur::Phase::Finished;
    check(matchCue(pos) == Cue::Victory, "Completion");

    Score::Bank bank;
    for (int i = 0; i < 4; ++i) {
        bank[i].resize(2 * Score::loopFrames(static_cast<Cue>(i)));
        bank[i][0] = 8000;
        bank[i][2 * Score::beat] = 1000 * (i + 1);
    }
    bank[int(Cue::Victory)].resize(4 * Score::bar);
    bank[int(Cue::Cast)] = {1200, -500, 100, 500};
    Score score(std::move(bank));
    score.setVolume(1);
    advance(score, Score::cycle);
    check(score.nextFrame().left == 8000 / 32768.f, "Exact loop point");
    score.request(Cue::Crossing);
    advance(score, Score::beat - 1);
    check(score.current() == Cue::Courtyard, "Wait for the next beat");
    check(score.nextFrame().left == 1000 / 32768.f, "Crossfade starts with outgoing audio");
    check(score.current() == Cue::Crossing, "Transition at beat");
    advance(score, Score::beat - 1);
    score.cast();
    const Stereo s = score.nextFrame();
    check(s.left == 1200 / 32768.f && s.right == -500 / 32768.f, "Independent stereo flourish");
    score.cast();
    check(score.nextFrame().right == 500 / 32768.f, "Fast reroll preserves decay");
    check(score.nextFrame().right == 0, "One-shot ends");
    // Change to the shorter loop during the last bar of the longer one.
    advance(score, 7 * Score::bar - 2 * Score::beat - 3);
    score.request(Cue::Homeward);
    advance(score, 5 * Score::bar);
    check(score.current() == Cue::Homeward && score.nextFrame().left == 8000 / 32768.f,
          "Six-bar loop stays in phase after a late switch");
    score.request(Cue::Victory);
    advance(score, Score::bar);
    check(score.current() == Cue::Victory, "Victory starts without waiting for loop");
    advance(score, Score::bar);
    check(score.current() == Cue::Courtyard, "Coda returns to idle");
    advance(score, Score::cycle);
    check(score.current() == Cue::Courtyard, "Victory does not retrigger");
    score.setVolume(0);
    advance(score, Score::rate / 10);
    score.cast();
    check(score.nextFrame().left == 0, "Music mute covers flourish");
    return errors != 0;
}
