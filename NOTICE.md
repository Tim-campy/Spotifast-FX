# Notice

Spotifast FX is an unofficial fork of Spotifast for Windows that plays
Spotify Soloist through FxSound's virtual audio driver, so the miniplayer's
equalizer, balance and mono are heard. It is not made, endorsed or supported
by the authors of Spotifast or FxSound, nor affiliated with Spotify.

Spotifast FX as a whole is distributed under the GNU Affero General Public
License, version 3 or (at your option) any later version: see `LICENSE`.
Its source is at https://github.com/Tim-campy/Spotifast-FX.

## What comes from where

- **Spotifast** (https://github.com/crmne/spotifast, from commit `8ded37c`,
  version 0.18.0), Copyright (c) 2026 Carmine Paolino, under the MIT
  License, kept in `LICENSE-MIT`. Everything not listed below comes from
  Spotifast, and its own code stays available under MIT.
- **FxSound** (https://github.com/fxsound2/fxsound-app, commit `576eb5d`),
  under the GNU AGPL v3 or later. Spotifast FX ships, unmodified, the signed
  `fxvad` virtual audio driver (version 14.1.0.0) and its installer tool
  `fxdevcon` from `Installer/Drivers/Version14/win10/`. No FxSound source
  code is copied into Spotifast FX; its audio routing and installer were
  read as a reference.
- **Changes made for Spotifast FX** (the Windows FX route in
  `src/soloist/native/windows.cpp` and `src/soloist/native.rs`, the
  equalizer click fix in `src/eq.rs`, the resume fix in `src/app.rs`, the
  fork's identity, and `docs/fx-route/` and `examples/fx-route/`) are
  Copyright (c) 2026 the Spotifast FX contributors, under the AGPL v3 or
  later.
- The layout of Windows' undocumented per-app output preference
  (`IAudioPolicyConfigFactory`) follows what EarTrumpet and SoundSwitch
  document; no code of theirs is copied.

Spotify is a trademark of Spotify AB. FxSound is a trademark of its owners.
