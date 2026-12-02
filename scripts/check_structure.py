#!/usr/bin/env python3
"""Check that the repository structure and module contracts are intact.

Verifies the required top-level layout, that every manifest module and program
has its folder and contract files, that no folder exists in a domain directory
without a manifest entry, and that engines/MODULES.md is up to date.
"""

from __future__ import annotations

import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))

import layer_check  # noqa: E402
import scaffold_modules  # noqa: E402

REQUIRED_PATHS = [
    "CMakeLists.txt",
    "CMakePresets.json",
    "README.md",
    "LICENSE",
    "CHANGELOG.md",
    "CONTRIBUTING.md",
    "SECURITY.md",
    "THIRD_PARTY_NOTICES.md",
    ".clang-format",
    ".editorconfig",
    ".gitattributes",
    ".gitignore",
    "cmake/CyberEngineOptions.cmake",
    "cmake/CyberEnginePhoton.cmake",
    "cmake/CyberEngineCompiler.cmake",
    "cmake/CyberEnginePlatform.cmake",
    "cmake/CyberEngineSanitizers.cmake",
    "cmake/CyberEngineModule.cmake",
    "cmake/version_generated.h.in",
    "engines/modules.json",
    "engines/MODULES.md",
    "developer/README.md",
    "editor/README.md",
    "programs/README.md",
    "external/README.md",
    "third_party/README.md",
    "content/README.md",
    "config/README.md",
    "templates/README.md",
    "samples/README.md",
    "tests/README.md",
    "tests/integration",
    "tests/stress",
    "tests/benchmarks",
    "tests/fixtures",
    "tools/README.md",
    "tools/test/README.md",
    "tools/reflect/README.md",
    "scripts/layer_check.py",
    "scripts/scaffold_modules.py",
    "scripts/check_structure.py",
    "docs/README.md",
    "docs/coding-standard.md",
    "docs/architecture/overview.md",
    "docs/architecture/module-contract.md",
    "docs/architecture/photon-boundary.md",
    "docs/architecture/build-system.md",
    "docs/adr/README.md",
    "docs/adr/0000-template.md",
    "docs/design/README.md",
]

# Files allowed directly inside a domain folder besides module folders.
DOMAIN_FILES = {"README.md", "MODULES.md", "modules.json"}


def check() -> list[str]:
    errors: list[str] = []
    for relative in REQUIRED_PATHS:
        if not (ROOT / relative).exists():
            errors.append(f"missing {relative}")

    manifest = layer_check.load_manifest()
    domains = layer_check.domains(manifest)

    expected_by_folder: dict[str, set[str]] = {d["path"]: set() for d in domains.values()}
    for module in manifest["modules"]:
        folder = domains[module["domain"]]["path"]
        expected_by_folder[folder].add(module["name"])
        base = ROOT / folder / module["name"]
        for relative in (
            "README.md",
            "docs/MODULE.md",
            f"include/cyber/{module['short']}",
            "src",
            "tests",
        ):
            if not (base / relative).exists():
                errors.append(f"{module['name']}: missing {folder}/{module['name']}/{relative}")

    for folder, expected in expected_by_folder.items():
        root = ROOT / folder
        if not root.is_dir():
            continue
        for child in root.iterdir():
            if child.is_dir() and child.name not in expected:
                errors.append(f"{folder}/{child.name}/ has no entry in engines/modules.json")
            elif child.is_file() and child.name not in DOMAIN_FILES:
                errors.append(f"unexpected file {folder}/{child.name}")

    program_names = {program["name"] for program in manifest.get("programs", [])}
    for name in program_names:
        for relative in ("README.md", "src"):
            if not (ROOT / "programs" / name / relative).exists():
                errors.append(f"program {name}: missing programs/{name}/{relative}")
    for child in (ROOT / "programs").iterdir():
        if child.is_dir() and child.name not in program_names:
            errors.append(f"programs/{child.name}/ has no entry in engines/modules.json")

    # ADR 0004: no third-party code, ever.
    third_party = ROOT / "third_party"
    if third_party.is_dir():
        for child in third_party.iterdir():
            if child.name != "README.md":
                errors.append(f"third_party/{child.name} is forbidden (ADR 0004: no third-party libraries)")

    index = ROOT / "engines" / "MODULES.md"
    if index.exists():
        current = index.read_text(encoding="utf-8")
        if current != scaffold_modules.modules_index(manifest):
            errors.append("engines/MODULES.md is stale; run scripts/scaffold_modules.py")

    return errors


def main() -> int:
    errors = check()
    if errors:
        print("Structure check failed:", file=sys.stderr)
        for error in errors:
            print(f"  - {error}", file=sys.stderr)
        return 1
    print("Structure check passed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
