# Crossroads audio

Editor startup and the Windows packaging script import these mono PCM recordings into `/Game/Audio/Crossroads`. Replace a source WAV to update it on the next preparation. Recording sources and licenses are in [CREDITS.md](CREDITS.md).

`PistolRoom` and `RifleRoom` use the supplied indoor recordings. The matching `Open` edits share the same onset and have shorter tails. The character blends the two according to nearby walls and overhead shelter. Listener occlusion filters sounds through closed geometry.

The AK‑12 uses the 1.83-second magazine take in `Tools/firearm_actions.py`. At base speed the release cue starts at 0.465 s, the seating cue at 1.265 s and the short latch cue at 1.625 s. These starts put the mechanical impacts near the magazine keyframes. The game scales the timeline to the actual reload duration. The other rifle reloads use the longer action tail. Handguns use the two shorter handling sounds.

To audition in Play In Editor, reload the AK‑12 at normal speed and with a quick magazine. Fire once in the open and once inside a concrete building. Walk through the doorway to hear the outdoor ambience give way to room tone.
