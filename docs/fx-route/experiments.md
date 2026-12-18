# FX route experiments

Results of the hypotheses in `CLAUDE.md`, including failures. Each entry
names the date, the machine, what was run, and the evidence.

Machine: Windows 11 Pro 10.0.26300, x86_64.

## H1. Route only `soloist.exe` to the fxvad endpoint

### H1(a) Soloist's own device option: REFUTED (2026-12-18)

Soloist 1.3.10.71 (build 1794592912, 20261113, g19412df6ea, windows/x86_64),
from the official Spotifast's download cache.

`soloist.exe --help` lists one device option:

```
-d, --pipewire-device <device>  If using PipeWire, route audio to this device (node name/ID)
```

It only applies to PipeWire. `soloist.exe ctl --help` has no device command
either. There is no way to pick a WASAPI endpoint from the command line.

Next: H1(b), per-application routing through `IAudioPolicyConfig`. Needs the
fxvad driver installed (H3) first.

### H1(b) `IAudioPolicyConfig`: CONFIRMED for a test child, PENDING for Soloist (2026-12-18)

Tool: `examples/fx-route/route.cpp` (`build.cmd route`). A child process
plays a 440 Hz tone at 0.05 (RMS 0.0354) on the default render endpoint,
opened like Soloist does (`MMDeviceEnumerator::GetDefaultAudioEndpoint` +
`IAudioClient3`, strings found in `soloist.exe`). The parent calls
`IAudioPolicyConfigFactory::SetPersistedDefaultAudioEndpoint` (IID
`ab3d4648-e242-459f-b02f-541c70306324`, `RoGetActivationFactory` of
`Windows.Media.Internal.AudioPolicyConfig`) for the child's pid, roles
console and multimedia, device
`\\?\SWD#MMDEVAPI#<endpoint id>#{e6327cad-dcec-4949-ae8a-991e976a79d2}`.
Default endpoint stayed on the JBL headphones throughout.

| Case | Set result | Child's stream | Process loopback RMS | fxvad loopback RMS |
| --- | --- | --- | --- | --- |
| T1: route before the child has any audio session | `0x80070057` E_INVALIDARG | JBL | 0.0351 | 0.0000 |
| T2: route after the stream is already playing | S_OK, Get returns fxvad | stays on JBL (session ACTIVE there) | 0.0351 | 0.0000 |
| T3: child opens a silent primer client (session exists), route, then opens the real stream | S_OK | **fxvad** (`GetDefaultAudioEndpoint` returns fxvad; JBL session inactive) | 0.0351 | **0.0354** |

Conclusions:
- The call needs the process to already own an audio session.
- It does not move a stream that is already open; it changes what
  `GetDefaultAudioEndpoint` returns inside that process for streams opened
  afterwards.
- Clearing (null HSTRING) works: a fresh `route.exe` process gets the JBL
  default again.
- The vtable layout above is right on build 26300 (Get returns what Set wrote).

Open for real Soloist: when it creates its session, and whether it reopens
its stream (pause, next track, device notification) so the route applies.
Tool modes for that: `route set|clear <pid> <endpoint>`, `route watch <pid> <endpoint>`.

#### Real Soloist (2026-12-18)

Soloist 1.3.10.71 under the official Spotifast, playing. Playback driven
with `soloist.exe ctl -D <account dir> pause|play|next`.

| Step | Soloist session | Process loopback RMS | fxvad loopback RMS |
| --- | --- | --- | --- |
| Playing, before routing | JBL, ACTIVE | 0.0116 | 0.0000 |
| `route set <pid> fxvad` (S_OK), +3 s | JBL, ACTIVE | 0.0136 | 0.0000 |
| `pause` | JBL, inactive | 0.0000 | 0.0000 |
| `play` | JBL, ACTIVE | 0.0164 | 0.0000 |
| `next` | JBL, ACTIVE | 0.0089 | 0.0000 |
| Soloist killed; Spotifast starts a new one (same exe path); `play` | **fxvad, ACTIVE** | 0.0054 | **0.0054** |
| Route cleared, Soloist killed; new one auto-resumes; `set` polled every 0.5 s | set accepted only after 3 s, stream already on JBL | 0.0070 | 0.0000 |

Conclusions:
- Soloist keeps one stream open across pause, resume and track changes,
  and does not reopen it when its per-app default changes.
- The route is persisted **per executable path**: a new `soloist.exe`
  process from the same path opens straight on fxvad, with no session first.
- A new Soloist opens its stream before the route can be set for its pid, so
  routing a fresh process takes one player restart, unless the route is
  already persisted from an earlier run.
- H2 holds for real Soloist: process loopback equals the fxvad loopback.
- State left: route cleared; Soloist playing on JBL; default endpoint JBL.

Not measured: player restart time (UNKNOWN); what a new Soloist does when
its persisted endpoint is missing (driver removed) (UNKNOWN); whether
Soloist reopens on a system default-device change (not run, it would change
the system default).

### H1(c) fxvad as system default: NOT RUN (needs explicit approval)

## H2. Process loopback still captures Soloist on a non-default endpoint

CONFIRMED for the test child (2026-12-18): in T3 the child played only on
fxvad (not the default) and process loopback of its pid read RMS 0.0351
against 0.0354 on the endpoint. Pending a repeat with real Soloist.

## H3. Driver installs and loads on current Windows 11

CONFIRMED on this machine (2026-12-18), with memory integrity ON.

Installed with the user's approval: elevated
`fxdevcon64.exe install "<fxsound-app>\Installer\Drivers\Version14\win10\x64\fxvad.inf"`
printed `Success`, exit 0. Result: driver package `oem80.inf` (provider
FxSound, class MEDIA), device `ROOT\MEDIA\0000` "FxSound Audio Enhancer"
status OK, service `FXVAD` Running from `system32\drivers\fxvad.sys`,
render endpoint "Alto-falantes (FxSound Audio Enhancer)"
`{0.0.0.00000000}.{d6697a30-b1b7-48fd-95a0-f3567ab3ddba}`.

**Side effect: Windows made the new endpoint the default output at once**
(console and multimedia), so the PC went silent. Restored to the JBL
headphones with `examples/fx-route/setdefault.cpp` (IPolicyConfig
`SetDefaultEndpoint`, all three roles). The installer must remember the
default before installing and put it back (also relevant to H5).

Undo: elevated `fxdevcon64 remove *DFX12`, then `pnputil /delete-driver oem80.inf`.

Earlier read-only checks:

Signatures (`Get-AuthenticodeSignature`, FxSound `576eb5d`,
`Installer/Drivers/Version14/win10/x64/`):

| File | Status | Signer |
| --- | --- | --- |
| `fxvadntamd64.cat` | Valid, timestamped | Microsoft Windows Hardware Compatibility Publisher |
| `fxvad.sys` | Valid, timestamped | Microsoft Windows Hardware Compatibility Publisher |
| `fxdevcon64.exe` | NotSigned | none |

The certificate ran 2020-12-15 to 2021-12-02; the Microsoft timestamp keeps
the signature valid. A Microsoft-signed (WHQL/attestation) driver is what
Secure Boot requires. `fxvad.inf`: `DriverVer = 03/17/2021,14.1.0.0`,
hardware id `*DFX12`.

Machine state, read-only: no `DFX`/FxSound device present, no FxSound
install. Memory integrity (HVCI) is ON
(`HKLM\...\DeviceGuard\Scenarios\HypervisorEnforcedCodeIntegrity\Enabled = 1`).
Secure Boot state: UNKNOWN (`Confirm-SecureBootUEFI` needs administrator).
Whether fxvad loads under HVCI: UNKNOWN until installed.

FxSound's installer runs `fxdevcon64 install "<dir>\fxvad.inf"` (and first
`fxdevcon64 remove *DFX12` if `dfxsetup check` finds an old one), see
`DfxInstall.cpp` lines 412-431.

## H4. FxSound app open at the same time

NOT RUN.

## H5. Default device is already fxvad

NOT RUN.

## H6. Latency and drift

MEASURED (2026-12-18), one run. The native worker counts frames dropped
when the render queue passes 100 ms and refills after it ran dry, logged
at each pause and at the end.

Debug build, fxvad to JBL Tour One M3 (Bluetooth), route started 15:12:13,
paused 15:45:18:

```
FX route dropped 0 ms to absorb drift
FX route ran dry 0 times
FX route started 33 min ago
```

No drift correction was needed in 33 minutes and the queue never ran dry.
The queue's actual level over time was not logged (UNKNOWN), so a slow
drift that stays inside 0 to 100 ms over this window cannot be ruled out;
runs longer than 33 minutes and other output devices: UNKNOWN.
The user heard clicks only while moving the EQ and balance sliders; that is
`eq::Processor` (see "EQ clicks" below), not the route.

## Phase 3 and 4 results (2026-12-18)

Fork debug build (`--no-default-features --features soloist-native-audio`),
Soloist from the fork's own folder
(`%LOCALAPPDATA%\paolino\spotifast-fx\data\soloist\builds\0b4c…\soloist.exe`).

- First play with no saved route: log "restarting Soloist onto the FX route"
  at 14:05:41, then "Soloist plays through the FX route" at 14:06:06, so the
  one-time restart cost about 25 s until sound returned.
- `route watch`: Soloist's session ACTIVE on fxvad only; process loopback
  and fxvad loopback both RMS 0.0052. Default endpoint stayed on JBL.
- Next app launch: route active at the first play (14:31:01) with no
  restart: the saved per-app route carries over between runs (option A).
- After closing the app, no `soloist.exe` was left running.
- User listening report, phase 3: plays once, no echo, no audible defects;
  pause, resume, next track and volume work.
- User listening report, phase 4: EQ bands and preamp change the sound live,
  balance silences the other side, MONO/STEREO work, volume works, no
  audible defects.

Not measured yet: drift and dropped frames over 30 minutes (H6), CPU cost
of the debug build (UNKNOWN), behaviour with the driver removed while the
route is saved (UNKNOWN), H4, H5 in practice.

## Phase 5 result (2026-12-18)

Mac volume model on the FX route: Soloist's source raised to 100% once the
route plays, Spotifast's slider is the output fader after the EQ and the
visualizers. Log of the run: route at the first play (14:59:54), no
"did not confirm its audio level", no failure. User listening report: no
jump at handover, slider works, zero silences with visualizers moving,
phone volume works, Equalizer section shows in Settings, level kept after
reopening. No errors.

## EQ clicks (2026-12-18)

The user heard clicks while dragging EQ and balance sliders. Measured with
a throwaway unit test (removed): largest step between consecutive samples
of a sine through `eq::Processor`, steady versus right after a change.

| Change | Steady | At the change |
| --- | --- | --- |
| Active band 6 to 7 dB, 100 Hz tone | 0.0067 | 0.0346 |
| Active band 6 to 7 dB, 1 kHz tone | 0.0710 | 0.1171 |
| Balance 0 to -0.8, 100 Hz tone | 0.0036 | 0.0443 |

Cause: `rebuild()` replaces every biquad with zeroed state, and preamp and
balance gains step at once. Shared with the built-in player. The user chose
to fix it in `eq.rs` for both players.

Fix (2026-12-18): every band keeps its place in the chain and a change
retunes the filters in place, keeping their history; preamp and balance
glide to a new setting over about 5 ms; unused filters follow the signal.
Regression test `eq::tests::changes_while_playing_do_not_click`. Full
library suite: 1903 passed. User listening report on the FX route: no
clicks when dragging bands, preamp and balance.

## Phase 6 results (2026-12-18)

User tests on the debug build, route playing:

- Output switched in Windows (headphones to speakers and back): music
  follows quickly, no Soloist restart.
- Bluetooth headphones turned off and on: works.
- PC suspended and woken while playing: works.
- `soloist.exe` ended in Task Manager: Spotifast restarted it 3 s later
  (log "Soloist exited: exit code 1", "Soloist failed: Stopped") and the
  route came back at the next play with no extra restart (17:17:33,
  `route watch`: session ACTIVE on fxvad, RMS 0.0894 / 0.0904). The music
  did not resume by itself: Spotifast's resume sent the old context
  `spotify:webapi:…`, which Soloist rejects (its log: "failed to parse
  playlist link", "playback_error"), so play did nothing until a song was
  picked. Inherited Spotifast behaviour, unrelated to the route.
- The four gaps from the device switches showed as "FX route ran dry 4
  times" in that session.

Not run yet: sample-rate change, driver disabled while playing, FxSound
app open (H4).

### Resume after a Soloist restart (2026-12-18)

After a restart, Spotifast resumed by transferring playback to the new
Soloist; with a `spotify:webapi:` context Soloist rejects it, and Spotify
either answered "Server error" or accepted and left Soloist stopped. Fix
(user approved, outside the audio scope): the song itself is played on
Soloist from its position when the transfer is refused, or when Soloist
is not reported playing 4 s after an accepted one. User tests: ending
`soloist.exe` resumes the song; driver disabled while playing: the route
is given up at 18:01:48, Soloist restarts on the normal output and the song
resumes at 18:01:56; default output unchanged after re-enabling.

## Phase 8: installer on the development PC (2026-12-18)

`dist/Spotifast-FX-0.18.0-fx.1-x64.msi` (release build with MilkDrop), on
this PC after removing the hand-installed driver. Verbose logs, lines the
custom actions write:

- Clean install: "fxvad device absent", "default output before: {…41baefc8…}"
  (JBL), "fxdevcon64 install exited 0; device present", "default output put
  back to {…41baefc8…} (0x00000000)". Afterwards the default is still the
  JBL, the FxSound endpoint exists, and HKLM\SOFTWARE\Spotifast FX\Driver
  InstalledByThisPackage = 1.
- Uninstall: "pnputil /delete-driver oem80.inf /uninstall exited 0; device
  gone", "fxvad device node removed"; Program Files folder and registry key
  gone.
- Update over an installed copy (same version): the driver is found and
  kept; ownership is kept.

Found while testing:
- `fxdevcon64 remove root\fxvad` prints "Driver removal failed" on x64;
  `pnputil /delete-driver <oemNN.inf> /uninstall` removes driver and
  package, but leaves a driverless `ROOT\MEDIA\0000` node with hardware id
  `Root\FXVAD` (the hardware id is `Root\FXVAD`, not `*DFX12` as CLAUDE.md
  had it). The package now counts only a node with a driver as present,
  removes driverless nodes before installing, and removes every node on
  uninstall (DiUninstallDevice).
- Spotifast's running-copy.c reported a closed app as running in
  Program Files (write access is denied, not shared); the per-machine
  package leaves it out and relies on Windows Installer's Restart Manager.

Not tested: a machine with FxSound installed (kept on uninstall by
FXSOUNDINSTALLED), a machine with Spotifast installed alongside, a
standard (non-admin) user entering admin credentials.
