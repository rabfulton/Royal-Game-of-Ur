// Exercise the in-game mixer offline, without a sound card. Write stereo s16le.
#include "score.h"

#include <cmath>
#include <fstream>
#include <iostream>

using namespace ur::audio;

int main(int argc, char **argv)
{
    if (argc != 3) {
        std::cerr << "usage: score_preview <music directory> <output.pcm>\n";
        return 1;
    }
    Score::Bank bank;
    int index = 0;
    for (auto name : {"courtyard", "opening", "crossing", "homeward", "victory", "cast"}) {
        std::ifstream in(std::string(argv[1]) + "/" + name + ".wav", std::ios::binary | std::ios::ate);
        if (!in || in.tellg() < 48)
            return 1;
        auto &pcm = bank[index++];
        pcm.resize((std::size_t(in.tellg()) - 44) / 2);
        if (!in.seekg(44).read(reinterpret_cast<char *>(pcm.data()), pcm.size() * 2))
            return 1;
    }
    const int end = bank[int(Cue::Victory)].size() / 2 + 20 * Score::bar;
    Score music(std::move(bank));
    music.setVolume(1);
    std::ofstream out(argv[2], std::ios::binary);
    for (int t = 0; t < end; ++t) {
        if (t == 4 * Score::bar)
            music.request(Cue::Opening);
        if (t == 8 * Score::bar)
            music.request(Cue::Crossing);
        if (t == 12 * Score::bar)
            music.request(Cue::Homeward);
        if (t == 16 * Score::bar)
            music.request(Cue::Victory);
        if (t == 5 * Score::bar + Score::rate / 4 || t == 13 * Score::bar + Score::rate / 3)
            music.cast();
        const auto frame = music.nextFrame();
        for (auto x : {frame.left, frame.right}) {
            const float tail = std::min(1.f, float(end - t) / Score::bar);
            const auto y = static_cast<std::int16_t>(32000.f * std::tanh(x) * tail);
            out.write(reinterpret_cast<const char *>(&y), sizeof(y));
        }
    }
    return !out || music.current() != Cue::Courtyard;
}
