<p align="center">
  <img src="docs/assets/images/logo.svg" alt="Spotifast FX logo" width="88" height="88">
</p>

<h1 align="center">Spotifast FX</h1>

<p align="center"><strong>Spotifast's Soloist mode with an equalizer you can hear, on Windows.</strong></p>

<p align="center">
  <a href="https://github.com/Tim-campy/Spotifast-FX/releases/latest"><strong>Download</strong></a> ·
  <a href="https://github.com/Tim-campy/Spotifast-FX/issues">Report a problem</a> ·
  <a href="https://github.com/crmne/spotifast">Spotifast</a>
</p>

> [!IMPORTANT]
> **Spotifast FX is an unofficial fork of [Spotifast](https://github.com/crmne/spotifast).**
> It is not made or supported by Spotifast's or FxSound's authors, nor
> affiliated with Spotify. Report its problems
> [here](https://github.com/Tim-campy/Spotifast-FX/issues), never to
> Spotifast.

## What it does

[Spotifast](https://github.com/crmne/spotifast) is a fast, native Spotify
client. Everything about the app itself, how to use it, its features and
its guides, is on [Spotifast's GitHub page](https://github.com/crmne/spotifast)
and [spotifast.rocks](https://spotifast.rocks).

On Windows, in Spotify Soloist mode, Spotifast can only watch Soloist's
audio for the visualizers, so its sound controls change nothing you hear.
Spotifast FX sends Soloist, and only Soloist, to the silent virtual speaker
of [FxSound](https://github.com/fxsound2/fxsound-app)'s audio driver, runs
it through those controls, and plays it on your real speakers or headphones.
In Soloist mode, these now work:

- **The equalizer**, both in the Winamp miniplayer and in **Settings >
  Equalizer**: the ten bands, the preamp and the presets change the sound
  as you move them, without clicks.
- **Balance** and **mono/stereo** in the miniplayer.
- **The volume slider** as the final output level, after the equalizer; at
  zero, the visualizers (spectrum, oscilloscope, MilkDrop) keep moving.

Your default output device and every other app are left alone. If the route
cannot play, for example without the driver, Soloist plays as usual,
without the equalizer.

## Install

Needs Windows 11 (x64), and Spotify Premium for Soloist.

1. Download `Spotifast-FX-<version>-x64.msi` from the
   [latest release](https://github.com/Tim-campy/Spotifast-FX/releases/latest).
2. Run it. The installer is not signed, so Windows SmartScreen says
   "Windows protected your PC": choose **More info**, then **Run anyway**.
3. Accept the administrator prompt: the one installer puts Spotifast FX in
   `Program Files` and installs FxSound's signed audio driver with it. Your
   default output device is kept.
4. Start Spotifast FX, sign in and set up Soloist. On the first song,
   Soloist restarts once (a few seconds of silence) to move onto the virtual
   speaker; from then on, it starts there.

Spotifast FX keeps its settings, sign-in and Soloist copy apart from
Spotifast's, so both can be installed. It does not update itself: install a
new version from the releases page. Uninstalling removes the driver too,
unless FxSound itself is installed or the driver was there before.

## Build from source

Windows 11 x64. Install:

- [Rust](https://rustup.rs) (rustup). The toolchain version is pinned in
  `rust-toolchain.toml`; rustup fetches it on the first build.
- [Visual Studio](https://visualstudio.microsoft.com/) 2022 or 2026 (the
  free Community edition is enough) with **Desktop development with C++**:
  the MSVC compiler, the Windows SDK, CMake and Ninja.
- [LLVM](https://github.com/llvm/llvm-project/releases), for libclang.
- [vcpkg](https://github.com/microsoft/vcpkg) with GLEW, for MilkDrop:

  ```
  git clone https://github.com/microsoft/vcpkg C:\vcpkg
  C:\vcpkg\bootstrap-vcpkg.bat -disableMetrics
  C:\vcpkg\vcpkg install glew:x64-windows-static
  ```

Then, in an **x64 Native Tools Command Prompt for VS** (it puts the
compiler, CMake and Ninja on PATH):

```
git clone https://github.com/Tim-campy/Spotifast-FX.git
cd Spotifast-FX
set LIBCLANG_PATH=C:\Program Files\LLVM\bin
set VCPKG_INSTALLATION_ROOT=C:\vcpkg
set CMAKE_GENERATOR=Ninja
cargo build --release --locked
```

The program is `target\release\spotifast.exe`. `CMAKE_GENERATOR=Ninja`
builds MilkDrop's libprojectM as a single Release configuration; Visual
Studio's own generator can mix debug runtime objects into it. To build
without MilkDrop, and without vcpkg, CMake and the variables above except
`LIBCLANG_PATH`:

```
cargo build --release --locked --no-default-features --features soloist-native-audio
```

**The installer.** With Python 3 and the [WiX Toolset](https://wixtoolset.org)
5.0.2 command line (`dotnet tool install --global wix --version 5.0.2`), in
the same prompt:

```
python packaging\windows\build-fx-msi.py target\release\spotifast.exe dist\Spotifast-FX.msi 0.18.0-fx.1
```

The version must match `Cargo.toml`'s. If `wix` is not on PATH, set `WIX`
to the command that runs it, such as `dotnet C:\path\to\wix.dll`.

**The FX route without the installer.** A build of your own needs FxSound's
driver installed once. Installing Spotifast FX's MSI does it; or, from an
administrator prompt:

```
packaging\windows\driver\x64\fxdevcon64.exe install packaging\windows\driver\x64\fxvad.inf root\fxvad
```

Windows then makes the new "FxSound Audio Enhancer" speakers the default
output: choose your own device again in **Settings > System > Sound**.
`docs/fx-route/` records how the route was designed and tested, and
`CONTRIBUTING.md` (Spotifast's) the checks to run before a change.

## License

Spotifast FX is distributed under the GNU Affero General Public License v3
or later ([LICENSE](LICENSE)). Spotifast's own code stays under the MIT
License ([LICENSE-MIT](LICENSE-MIT)). [NOTICE.md](NOTICE.md) lists what
comes from each project.
