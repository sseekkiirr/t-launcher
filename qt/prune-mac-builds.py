"""Retain the two most recently verified local macOS test builds."""
from pathlib import Path
import plistlib
import re
import shutil
import sys


def prune(root):
    if root.is_symlink():
        return
    builds = []
    for stage in root.glob("qt-package-??????"):
        if (stage.is_symlink() or not stage.is_dir()
                or not re.fullmatch(r"qt-package-[A-Za-z0-9]{6}", stage.name)):
            continue
        app = stage / "t-launcher.app"
        if not app.exists():
            app = stage / "t-launcher Qt.app"
        marker = stage / ".verified"
        if app.is_symlink() or marker.is_symlink() or not marker.is_file():
            continue
        try:
            info = plistlib.loads((app / "Contents/Info.plist").read_bytes())
        except (OSError, plistlib.InvalidFileException):
            continue
        if (info.get("CFBundleIdentifier") == "local.t-launcher.qt"
                and info.get("CFBundleShortVersionString") == "0.0.0"):
            builds.append((marker.stat().st_mtime_ns, app))

    for _, app in sorted(builds, reverse=True)[2:]:
        print("Removing old test build", app, file=sys.stderr)
        shutil.rmtree(app)
        (app.parent / ".verified").unlink()
        if not any(app.parent.iterdir()):
            app.parent.rmdir()


if __name__ == "__main__":
    prune(Path(__file__).resolve().parents[1] / "release")
