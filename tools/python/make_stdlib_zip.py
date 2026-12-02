"""Packs CPython's standard library into python3XX.zip for embedding (ADR 0022).

    python -I make_stdlib_zip.py <Lib folder> <output zip>

Run it with the same CPython the engine embeds: the .pyc files it compiles
must match that interpreter. Tests, IDLE, Tk, ensurepip, site-packages and
other parts a game never uses are left out. The zip is written to a
temporary name and moved into place, so a failed run leaves no partial file.
"""

import os
import sys
import zipfile

# Folders (anywhere in the tree) that are never packed.
SKIP_FOLDERS = {
    "__pycache__", "site-packages", "test", "tests", "idle_test", "idlelib", "tkinter", "turtledemo",
    "ensurepip", "venv", "_pyrepl", "pydoc_data",
}
# Top-level modules that are never packed.
SKIP_MODULES = {"antigravity.py", "this.py", "turtle.py", "__hello__.py", "_android_support.py",
                "_apple_support.py", "_ios_support.py", "_osx_support.py", "_aix_support.py"}


def pack(library, output):
    temporary = output + ".tmp"
    os.makedirs(os.path.dirname(os.path.abspath(output)), exist_ok=True)
    count = 0
    with zipfile.PyZipFile(temporary, "w", compression=zipfile.ZIP_DEFLATED, optimize=0) as archive:
        for entry in sorted(os.listdir(library)):
            path = os.path.join(library, entry)
            if os.path.isdir(path):
                if entry in SKIP_FOLDERS or not os.path.isfile(os.path.join(path, "__init__.py")):
                    continue
                count += pack_package(archive, path, entry)
            elif entry.endswith(".py") and entry not in SKIP_MODULES:
                archive.writepy(path)
                count += 1
    os.replace(temporary, output)
    return count


def pack_package(archive, path, name):
    """writepy without the skipped sub-folders (it would take them all)."""
    count = 0
    for file in sorted(os.listdir(path)):
        full = os.path.join(path, file)
        if os.path.isdir(full):
            if file in SKIP_FOLDERS or not os.path.isfile(os.path.join(full, "__init__.py")):
                continue
            count += pack_package(archive, full, f"{name}/{file}")
        elif file.endswith(".py"):
            archive.writepy(full, basename=name)
            count += 1
    return count


def main():
    if len(sys.argv) != 3:
        print(__doc__.strip(), file=sys.stderr)
        return 2
    library, output = sys.argv[1], sys.argv[2]
    if not os.path.isfile(os.path.join(library, "os.py")):
        print(f"{library} is not a Python standard library folder", file=sys.stderr)
        return 1
    count = pack(library, output)
    print(f"packed {count} modules into {output}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
