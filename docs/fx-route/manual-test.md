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

## Phase 6: robustness

With the route playing:

1. Change the output in Windows (quick settings, sound output) from the
   headphones to the speakers and back: the music follows within about a
   second, Soloist does not restart, the EQ still applies.
2. Turn the Bluetooth headphones off: the music moves to the next default
   output. Turn them on and pick them again: it moves back.
3. Change the output's sample rate in the Sound control panel (Advanced):
   the music continues after a short gap.
4. Sleep the PC while playing, wake it, press play: music returns, through
   the EQ (with at most one Soloist restart).
5. In Task Manager, end `soloist.exe`: Spotifast restarts it and the route
   comes back by itself (log: "the FX route lost its capture" or a plain
   restart, then "Soloist plays through the FX route").
6. Driver gone (needs administrator, approval first): disable "FxSound Audio
   Enhancer" in Device Manager while playing: the music must not play twice;
   within a few seconds Soloist restarts on the normal output without EQ.
   Re-enable it, check the default output did not change, reopen Spotifast:
   the route comes back after one restart.

## Phase 8: installer

Build it (README, "Build from source"), then on a Windows 11 PC:

1. Clean machine (no Spotifast FX, no fxvad): run the MSI with a log,
   `msiexec /i Spotifast-FX-<version>-x64.msi /l*v install.log`. One
   administrator prompt. In the log: "fxvad device absent", "default output
   before: {…}", "fxdevcon64 install exited 0; device present", and, if
   Windows moved the default, "default output put back to {…} (0x00000000)".
   Afterwards: the default output is the one from before; "FxSound Audio
   Enhancer" speakers exist; `HKLM\SOFTWARE\Spotifast FX\Driver`
   `InstalledByThisPackage = 1`; `Program Files\Spotifast FX\Spotifast FX.exe`.
2. Start Spotifast FX from the Start menu, sign in, play in Soloist: one
   Soloist restart, then the EQ is heard (phases 3 to 5).
3. Run the same MSI again: it updates in place; the driver stays.
4. Uninstall (Settings > Apps, or `msiexec /x … /l*v uninstall.log`): in the
   log, "pnputil /delete-driver oemNN.inf /uninstall exited 0; device gone"
   and "fxvad device node removed"; the folder and registry key are gone,
   and the default output is unchanged.
5. With FxSound installed first: installing finds the driver ("present") and
   never installs or owns it; uninstalling Spotifast FX keeps it, and FxSound
   still works. (Not run yet.)
6. With FxSound's app open at the same time (H4): Soloist may be heard twice.
   (Not run yet.)
7. With Spotifast installed from its own MSI: both run, each with its own
   settings and sign-in. (Not run yet.)
8. A standard user entering an administrator's password: the program lands
   in Program Files and the default output kept is that user's. (Not run yet.)

## Identity

The window title (playing, paused, nothing playing), the sign-in screen,
Task Manager, the tray, Windows' media controls, the volume mixer and About
say Spotifast FX; About's fork line is in the interface language; Spotify's
device list shows "Spotifast FX Soloist (…)".
