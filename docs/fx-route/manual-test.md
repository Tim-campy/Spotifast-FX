# FX route manual tests

What needs ears or a real Soloist session. Record the date, the build and
the result of each run in `experiments.md` or below.

Tools: `examples/fx-route/` (`build.cmd endpoints`, `build.cmd route`).
`route watch <soloist pid> <fxvad endpoint id>` shows where Soloist plays and
the level the process capture and the fxvad endpoint see.

## Phase 3: own output, no DSP

Setup: fxvad installed, official Spotifast closed, the fork's
`target\debug\spotifast.exe` started, Soloist mode on, miniplayer open.

1. First play after a fresh Soloist path (no saved route): music starts on
   the normal output, then Soloist restarts once within a few seconds and
   playback comes back. Expected log lines: "restarting Soloist onto the FX
   route", then "Soloist plays through the FX route".
2. After that: `route watch` shows Soloist's session ACTIVE on fxvad only, and
   the music is heard once, on the real device, with no echo or crackle.
3. Pause, resume, next track: sound comes back each time, no burst of old
   audio after resume.
4. Volume in Spotifast changes the level (still Soloist's own volume in this
   phase).
5. Close the fork, including from Task Manager: no `soloist.exe` left
   running (`tasklist | findstr soloist`).
6. The default output in Windows' sound settings is unchanged throughout.

## Phase 4: DSP

With the route playing and the miniplayer open: EQ bands and preamp change
the sound live; balance fully left silences the right side and the reverse;
MONO makes both sides the same, STEREO undoes it.

## Phase 5: volume

1. Once the route plays, Soloist's own volume goes to 100% within a moment
   (the Spotify app on the phone shows 100%), and the sound keeps the level
   the slider shows, with no jump.
2. The slider changes the level; at zero the music is silent and the
   visualizers keep moving.
3. A volume change from the phone moves Spotifast's slider and the heard
   level, then Spotify's indicator returns to 100%.
4. The Equalizer section shows in Spotifast's Settings while the route plays.
5. Close and reopen: the level is the one left last.

## EQ clicks (shared with the built-in player)

While music plays, drag each EQ band, the preamp and the balance slowly and
quickly: no clicks. Repeat once with the built-in player (Soloist off).
