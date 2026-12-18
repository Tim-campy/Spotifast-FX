# fxvad driver

Copied unmodified from FxSound (https://github.com/fxsound2/fxsound-app),
commit `576eb5d`, folder `Installer/Drivers/Version14/win10/x64/`, under
the GNU AGPL v3 or later. `fxvad.sys` and `fxvadntamd64.cat` carry
Microsoft's Windows Hardware Compatibility Publisher signature (timestamped);
`fxdevcon64.exe` is unsigned. Driver version 14.1.0.0
(`DriverVer = 03/17/2021,14.1.0.0`), hardware id `*DFX12`, device
"FxSound Audio Enhancer".

Never edit these files, their line endings included (`.gitattributes`
marks them binary): any change invalidates the catalog's signature.
`SHA256SUMS` lists their hashes; `build-fx-msi.py` refuses files that differ.
