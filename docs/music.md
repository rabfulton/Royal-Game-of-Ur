# The Twenty Squares

The music comes from a single Sound performance, preserved in `assets/music/The-Twenty-Squares.wav`. The lyre is inspired by the [instruments excavated at Ur](https://collections.penn.museum/collections/object/42298). The melody, tuning and arrangement are modern interpretations.

The title has a music toggle. In a match, choose **Settings → Music → Off, Soft or Full**. The separate effects switch controls the physical clatter and counters.

| File | Length | Behaviour |
| --- | ---: | --- |
| courtyard.wav | 24 s | Sparse plucked opening. Loops on the title screen and after the closing cadence. |
| opening.wav | 24 s | Quiet hand percussion enters for the roll-off and opening moves. |
| crossing.wav | 24 s | Interlocking strings and pipe enter when the first piece comes home or turn 14 begins, whichever comes first. |
| homeward.wav | 18 s | A quicker pattern over the same pulse when either side has scored five pieces. |
| victory.wav | 12.15 s | One flourish at match completion, then the opening phrase returns and decays into the courtyard. |

## Playback

Use the stereo 48 kHz PCM16 WAVs for sample-accurate playback. The four loops share an 80 BPM pulse in 4/4. Each file wraps 150 ms before the downbeat. A short overlap blends the room tails while keeping the next attack intact. The game preserves beat position across changes, wrapping the shorter homeward cue at six bars. Ordinary transitions crossfade for one beat. The winning move cues a faster 125 ms handover to the final accent. Resuming a game selects the cue from the restored position.

## Rebuilding the audio

The game embeds the five edited clips. Building from the supplied files requires no audio tools. To re-cut them, run `python3 tools/cut_score.py` with NumPy installed. This overwrites only the five edited WAVs.

To hear the music transitions in a condensed match, render the same score mixer offline on Linux. The preview omits the tabletop effects.

```sh
mkdir -p build/music
c++ -std=c++20 -O2 -Isrc/audio -Isrc/core tools/score_preview.cpp src/audio/score.cpp -o build/score_preview
build/score_preview assets/music build/music/preview.pcm
ffmpeg -f s16le -ar 48000 -ac 2 -i build/music/preview.pcm -af volume=4dB build/music/At-the-Table.wav
```
