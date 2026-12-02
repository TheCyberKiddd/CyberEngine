#!/usr/bin/env python3
"""Create sub-engine and program folders and contract documents from engines/modules.json.

The script is idempotent. It always regenerates engines/MODULES.md. It does not
overwrite an existing README.md or docs/MODULE.md unless --force is passed, so
hand-written contract detail added after scaffolding is preserved.
"""

from __future__ import annotations

import argparse
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))

import layer_check  # noqa: E402

OWNER = "@TheCyberKiddd"


def write_file(path: pathlib.Path, text: str, force: bool = False) -> bool:
    if path.exists() and not force:
        return False
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8", newline="\n")
    return True


def ensure_dir(path: pathlib.Path) -> None:
    """Create `path`; keep a .gitkeep only while the folder has no other content."""
    path.mkdir(parents=True, exist_ok=True)
    keep = path / ".gitkeep"
    has_content = any(child for child in path.iterdir() if child.name != ".gitkeep")
    if has_content and keep.exists():
        keep.unlink()
    elif not has_content and not keep.exists():
        keep.write_text("", encoding="utf-8")


def bullet_list(items: list[str]) -> str:
    return "\n".join(f"- {item}" for item in items)


def code_list(items: list[str], empty: str = "None") -> str:
    return ", ".join(f"`{item}`" for item in items) if items else empty


def milestone_label(manifest: dict, milestone_id: str) -> str:
    for milestone in manifest.get("milestones", []):
        if milestone["id"] == milestone_id:
            return f"{milestone['id']} — {milestone['title']}"
    return milestone_id


def split_dependencies(manifest: dict, deps: list[str]) -> tuple[list[str], list[str]]:
    engine = layer_check.engine_modules(manifest)
    own = [dep for dep in deps if dep in engine]
    photon = [dep for dep in deps if dep not in engine]
    return own, photon


def module_readme(manifest: dict, module: dict) -> str:
    if module["status"] == "planned":
        status_note = (
            "The folder exists before its CMake target so the architecture is navigable.\n"
            "`CMakeLists.txt` is added, and the status moves to `scaffolded`, when the\n"
            "sub-engine's milestone starts."
        )
    else:
        status_note = (
            "Built by `CMakeLists.txt` with `cyber_engine_add_module`; its tests are\n"
            "registered with `cyber_engine_add_test` and run under `ctest`."
        )
    return f"""# {module['name']}

**Status:** {module['status']} · **Domain:** {module['domain']} · **Layer:** {module['layer']} · **Kind:** {module['kind']} · **Milestone:** {milestone_label(manifest, module['milestone'])}

{module['purpose']}

The binding contract for this sub-engine is [docs/MODULE.md](docs/MODULE.md).
Read it before adding code or changing a public header.

## Layout

- `include/cyber/{module['short']}/` — public headers. Self-contained; namespace `cyber::{module['short']}`.
- `src/` — private implementation. Never included from outside this folder.
- `tests/` — unit tests owned by this sub-engine.
- `docs/` — the contract and design notes for this sub-engine.

{status_note}
"""


def module_contract(manifest: dict, module: dict) -> str:
    own, photon = split_dependencies(manifest, module["depends"])
    return f"""# {module['name']} — module contract

**Domain:** {module['domain']}
**Kind:** {module['kind']}
**Layer:** {module['layer']}
**Order:** {module['order']}
**Status:** {module['status']}
**Milestone:** {milestone_label(manifest, module['milestone'])}
**Owner:** {OWNER}

## Purpose

{module['purpose']}

## Public API

`{module['public_api']}`, namespace `cyber::{module['short']}`.

Only headers under this path are public. Everything under `src/` is private.
Public headers compile on their own and never include another module's
private headers.

## Dependencies

Engine: {code_list(own)}

Photon Renderer: {code_list(photon)}

Forbidden: {code_list(module['forbidden'])}

Dependencies point downward in `order`. Photon modules are used only where
their visibility admits this module's domain. See
[docs/architecture/module-contract.md](../../../docs/architecture/module-contract.md).

## Invariants

{bullet_list(module['invariants'])}

## Non-goals

{bullet_list(module['non_goals'])}

## Tests

{module['tests']}

## Budgets

{module['budgets']}
"""


def program_readme(manifest: dict, program: dict) -> str:
    return f"""# {program['name']}

**Status:** {program['status']} · **Domain:** {program['domain']} · **Milestone:** {milestone_label(manifest, program['milestone'])}

{program['purpose']}

## Links

{code_list(program['depends'])}

## Layout

- `src/` — the program's entry point and program-only code.

Programs are thin. Logic that another program or a test could reuse belongs in
a sub-engine, not here.
"""


def modules_index(manifest: dict) -> str:
    doms = layer_check.domains(manifest)
    lines = [
        "# Sub-engines",
        "",
        "This file is generated from [`modules.json`](modules.json) by",
        "`scripts/scaffold_modules.py`. Do not edit it by hand.",
        "",
        "Every sub-engine is an independently buildable static library with a written",
        "contract in `docs/MODULE.md`. A folder exists before its CMake target so the",
        "architecture is visible from the start.",
        "",
        "## Dependency law",
        "",
        "1. Dependencies point downward in `order`, never upward. Engine orders start at",
        "   100; orders 0–99 belong to Photon Renderer.",
        "2. `runtime` code never depends on `developer` or `editor` code; `developer`",
        "   never depends on `editor`.",
        "3. Photon modules are reached only where their visibility admits the domain.",
        "   Renderer internals are never visible; the renderer is reached through",
        "   `cybergraphics_api` and `cyber_render_bridge`.",
        "4. No module includes another module's `src/`.",
        "5. Every Photon module name and include root is reserved.",
        "6. `scripts/layer_check.py` enforces all of the above.",
        "",
        "## Domains",
        "",
        "| Domain | Folder | Ships | May depend on | Purpose |",
        "|---|---|---|---|---|",
    ]
    for domain in doms.values():
        lines.append(
            f"| `{domain['name']}` | `{domain['path']}/` | {'yes' if domain['ships'] else 'no'} | "
            f"{', '.join(domain['may_depend_on'])} | {domain['purpose']} |"
        )

    lines += [
        "",
        "## Modules",
        "",
        "| Module | Domain | Layer | Order | Kind | Status | Milestone | Engine dependencies |",
        "|---|---|---:|---:|---|---|---|---|",
    ]
    for module in sorted(manifest["modules"], key=lambda m: m["order"]):
        own, _ = split_dependencies(manifest, module["depends"])
        deps = "<br>".join(own) if own else "—"
        path = f"../{doms[module['domain']]['path']}/{module['name']}/"
        if doms[module["domain"]]["path"] == "engines":
            path = f"{module['name']}/"
        lines.append(
            f"| [`{module['name']}`]({path}) | {module['domain']} | {module['layer']} | {module['order']} | "
            f"{module['kind']} | {module['status']} | {module['milestone']} | {deps} |"
        )

    lines += [
        "",
        "## Programs",
        "",
        "| Program | Domain | Status | Milestone | Links |",
        "|---|---|---|---|---|",
    ]
    for program in manifest.get("programs", []):
        lines.append(
            f"| [`{program['name']}`](../programs/{program['name']}/) | {program['domain']} | "
            f"{program['status']} | {program['milestone']} | {', '.join(program['depends'])} |"
        )

    external = manifest.get("external", {})
    lines += [
        "",
        f"## {external.get('provider', 'Photon Renderer')} modules",
        "",
        "Provided by the renderer repository. Names and include roots are reserved.",
        "",
        "| Module | Include root | Visibility to the engine |",
        "|---|---|---|",
    ]
    for module in external.get("modules", []):
        lines.append(f"| `{module['name']}` | `cyber/{module['short']}/` | {module['visibility']} |")

    lines += [
        "",
        "Visibility: `runtime` — any domain; `developer` — developer and editor domains",
        "only; `internal` — never linked by the engine.",
        "",
        "## Contracts",
        "",
        "| Contract | Provider | Public API | Visibility | Purpose |",
        "|---|---|---|---|---|",
    ]
    for contract in manifest.get("contracts", []):
        lines.append(
            f"| `{contract['name']}` | {contract['provider']} | `{contract['public_api']}` | "
            f"{contract['visibility']} | {contract['purpose']} |"
        )

    lines += ["", "## Milestones", "", "| Milestone | Title | Goal |", "|---|---|---|"]
    for milestone in manifest.get("milestones", []):
        lines.append(f"| {milestone['id']} | {milestone['title']} | {milestone['goal']} |")
    lines.append("")
    return "\n".join(lines)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--force", action="store_true", help="overwrite README.md and docs/MODULE.md")
    args = parser.parse_args()

    manifest = layer_check.load_manifest()
    errors = layer_check.validate_manifest(manifest)
    if errors:
        print("Refusing to scaffold from an invalid manifest:", file=sys.stderr)
        for error in errors:
            print(f"  - {error}", file=sys.stderr)
        return 1

    for module in manifest["modules"]:
        base = layer_check.module_dir(manifest, module)
        ensure_dir(base / "include" / "cyber" / module["short"])
        ensure_dir(base / "src")
        ensure_dir(base / "tests")
        write_file(base / "README.md", module_readme(manifest, module), args.force)
        write_file(base / "docs" / "MODULE.md", module_contract(manifest, module), args.force)

    for program in manifest.get("programs", []):
        base = ROOT / "programs" / program["name"]
        ensure_dir(base / "src")
        write_file(base / "README.md", program_readme(manifest, program), args.force)

    write_file(ROOT / "engines" / "MODULES.md", modules_index(manifest), force=True)
    print(
        f"Scaffolded {len(manifest['modules'])} sub-engines and "
        f"{len(manifest.get('programs', []))} programs."
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
