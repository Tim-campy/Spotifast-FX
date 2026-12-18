# The FX route

How Spotifast FX makes Spotifast's equalizer, balance, mono and volume heard
in Spotify Soloist mode on Windows. User-facing install and build steps are
in the repository's README; the behaviour is described for users in
`docs/_reference/soloist.md` (Native audio).

```
soloist.exe ──(per-app output preference)──► fxvad "FxSound Audio Enhancer" (silent)
     │ process loopback capture (WASAPI, the Soloist process tree only)
     ▼
eq::Processor (EQ, preamp, balance, mono) ─► visualizers (pre-volume)
     ▼
limiter ─► output fader ─► WASAPI render on the default real device
```

Where it lives:

- `src/soloist/native/windows.cpp`: capture, the per-app preference
  (`IAudioPolicyConfigFactory`), the render queue, device changes and the
  route's fallbacks. Events and control bits are listed in `audio.h`.
- `src/soloist/native.rs`: the DSP and volume model, and how the route's
  events restart Soloist or turn the route off for a run.
- `packaging/windows/spotifast-fx.wxs`, `fx-driver.c`, `build-fx-msi.py`:
  the per-machine installer with the driver from `packaging/windows/driver/`.

Files here:

- `experiments.md`: hypotheses H1 to H6 and every phase's results, failures
  included, with the evidence.
- `manual-test.md`: what needs ears or a real install, to run before a
  release.

Tools for experiments are in `examples/fx-route/` (`build.cmd <name>`):
`endpoints` lists outputs and defaults, `setdefault` sets the default output,
`route` sets, clears or watches a process's per-app output.
