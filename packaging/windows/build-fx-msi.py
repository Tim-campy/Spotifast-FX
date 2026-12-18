#!/usr/bin/env python3
"""Build Spotifast FX's Windows Installer package (spotifast-fx.wxs).

    python packaging/windows/build-fx-msi.py EXECUTABLE PACKAGE VERSION

EXECUTABLE is the release spotifast.exe (x64), PACKAGE the .msi to write,
VERSION the release (0.18.0-fx.1; Windows Installer compares 0.18.0).

Needs Windows, the MSVC x64 compiler on PATH (a Visual Studio x64 developer
prompt) for the custom actions, and the WiX Toolset 5.0.2 command line:
`wix` on PATH, or WIX set to the command that runs it, such as
`dotnet C:\\path\\to\\wix.dll`. It reuses Spotifast's build-msi.py helpers
and refuses driver files that differ from driver/SHA256SUMS.
"""

import argparse
import hashlib
import importlib.util
import os
from pathlib import Path
import shlex
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
DRIVER = HERE / "driver"
ACTIONS = ("fx-driver.c",)
LIBRARIES = ("msi.lib", "setupapi.lib", "ole32.lib", "advapi32.lib", "newdev.lib")

spec = importlib.util.spec_from_file_location("build_msi", HERE / "build-msi.py")
upstream = importlib.util.module_from_spec(spec)
spec.loader.exec_module(upstream)


def check_driver():
    """The driver files exactly as copied from FxSound: a changed byte breaks the signature."""
    for line in (DRIVER / "SHA256SUMS").read_text(encoding="ascii").splitlines():
        digest, name = line.split(maxsplit=1)
        path = DRIVER / "x64" / name.lstrip("*")
        if hashlib.sha256(path.read_bytes()).hexdigest() != digest:
            raise SystemExit(f"{path} differs from driver/SHA256SUMS; restore FxSound's file")


def build(executable, package, version):
    executable = Path(executable).resolve()
    package = Path(package).resolve()
    wix_arch, machine = upstream.ARCHES["amd64"]
    numeric = upstream.numeric_version(version)
    if upstream.pe_machine(executable) != machine:
        raise SystemExit(f"{executable} is not an x64 build")
    found = upstream.file_version(executable)
    if found != numeric:
        raise SystemExit(f"{executable} is version {found}, not {numeric}")
    check_driver()
    wix = shlex.split(os.environ.get("WIX", "wix"), posix=False)
    with tempfile.TemporaryDirectory(prefix="spotifast-fx-msi-") as directory:
        work = Path(directory)
        actions = work / "custom-actions.dll"
        upstream.run(["cl", "/nologo", "/W4", "/WX", "/O1", "/MT", "/guard:cf", "/LD",
                      *(HERE / name for name in ACTIONS), f"/Fe{actions}", "/link", "/guard:cf", *LIBRARIES],
                     cwd=work)
        if upstream.pe_machine(actions) != machine:
            raise SystemExit("The MSVC environment does not build for x64")
        rtf = work / "license.rtf"
        rtf.write_text(upstream.license_rtf((ROOT / "LICENSE").read_text(encoding="utf-8")), encoding="ascii")
        for extension in upstream.EXTENSIONS:
            upstream.run([*wix, "extension", "add", "-g", extension])
        variables = dict(
            Version=numeric, Executable=executable, Root=ROOT, Driver=DRIVER / "x64",
            DriverOrigin=DRIVER / "ORIGIN.md", CustomActions=actions, LicenseRtf=rtf, Icon=HERE / "spotifast.ico",
        )
        command = [*wix, "build", HERE / "spotifast-fx.wxs", "-arch", wix_arch]
        for extension in upstream.EXTENSIONS:
            command += ["-ext", extension]
        for name, value in variables.items():
            command += ["-d", f"{name}={value}"]
        command += ["-intermediatefolder", work / "obj", "-pdbtype", "none", "-o", package]
        upstream.run(command, cwd=work)
    if not package.is_file():
        raise SystemExit(f"WiX did not write {package}")


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("executable", type=Path)
    parser.add_argument("package", type=Path)
    parser.add_argument("version")
    args = parser.parse_args(argv)
    build(args.executable, args.package, args.version)


if __name__ == "__main__":
    main()
