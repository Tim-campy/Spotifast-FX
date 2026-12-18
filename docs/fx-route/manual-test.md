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

## Phase 4 and later

To be written with each phase.
