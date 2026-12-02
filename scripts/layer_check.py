#!/usr/bin/env python3
"""Validate the Cyber Engine module dependency law.

The manifest in engines/modules.json is the source of truth. This script checks:

  * module names, short names, layers, orders, kinds, and statuses are valid
  * no engine module reuses a name or include root reserved by Photon Renderer
  * every dependency exists and points to a lower order (or a declared contract)
  * domain rules hold: runtime never depends on developer or editor code
  * Photon modules are used only where their visibility admits the domain
  * the dependency graph is acyclic
  * CMake module declarations agree with the manifest
  * source files only include public headers from declared dependencies
  * programs only depend on modules their domain may use
"""

from __future__ import annotations

import argparse
import json
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
MANIFEST = ROOT / "engines" / "modules.json"

VALID_STATUS = {"planned", "scaffolded", "active", "stable", "deprecated"}
VALID_KINDS = {"service", "content", "simulation", "framework", "integration", "developer", "editor"}
VALID_VISIBILITY = {"runtime", "developer", "internal"}
MILESTONE_RE = re.compile(r"^M[0-9]+$")
NAME_RE = re.compile(r"^cyber_[a-z][a-z0-9_]*$")
ENGINE_ORDER_MIN = 100
CMAKE_KEYWORDS = {
    "NAME",
    "LAYER",
    "DOMAIN",
    "DEPENDS",
    "SOURCES",
    "PUBLIC_HEADERS",
    "PRIVATE_DEPS",
}
SOURCE_SUFFIXES = {".h", ".hpp", ".inl", ".cpp", ".cc", ".c"}


# --------------------------------------------------------------------------- #
# Manifest access
# --------------------------------------------------------------------------- #


def load_manifest(path: pathlib.Path = MANIFEST) -> dict:
    with path.open("r", encoding="utf-8") as handle:
        return json.load(handle)


def domains(manifest: dict) -> dict[str, dict]:
    return {domain["name"]: domain for domain in manifest.get("domains", [])}


def contracts(manifest: dict) -> dict[str, dict]:
    return {contract["name"]: contract for contract in manifest.get("contracts", [])}


def external_modules(manifest: dict) -> dict[str, dict]:
    return {module["name"]: module for module in manifest.get("external", {}).get("modules", [])}


def engine_modules(manifest: dict) -> dict[str, dict]:
    return {module["name"]: module for module in manifest.get("modules", [])}


def module_dir(manifest: dict, module: dict) -> pathlib.Path:
    return ROOT / domains(manifest)[module["domain"]]["path"] / module["name"]


def visibility_admits(visibility: str, domain: str, manifest: dict) -> bool:
    """Return True when a Photon module or contract with `visibility` may be used from `domain`."""
    if visibility == "internal":
        return False
    if visibility == "runtime":
        return True
    # "developer" visibility: admitted by any domain that may depend on developer code.
    return "developer" in domains(manifest).get(domain, {}).get("may_depend_on", [])


# --------------------------------------------------------------------------- #
# Manifest validation
# --------------------------------------------------------------------------- #


def validate_manifest(manifest: dict) -> list[str]:
    errors: list[str] = []
    doms = domains(manifest)
    externals = external_modules(manifest)
    contract_map = contracts(manifest)
    modules = manifest.get("modules", [])

    for name, domain in doms.items():
        for target in domain.get("may_depend_on", []):
            if target not in doms:
                errors.append(f"domain {name}: may_depend_on unknown domain {target}")
        if not (ROOT / domain["path"]).is_dir():
            errors.append(f"domain {name}: folder {domain['path']}/ does not exist")

    reserved_names = set(externals)
    reserved_shorts = {module["short"] for module in externals.values()}
    reserved_shorts.add("engine")  # include/cyber/engine/ holds generated build metadata
    reserved_shorts.add("engine_test")  # include/cyber/engine_test/ is the test runner

    for module in externals.values():
        if module.get("visibility") not in VALID_VISIBILITY:
            errors.append(f"external {module['name']}: invalid visibility {module.get('visibility')!r}")
    for contract in contract_map.values():
        if contract.get("visibility") not in VALID_VISIBILITY:
            errors.append(f"contract {contract['name']}: invalid visibility {contract.get('visibility')!r}")

    names: set[str] = set()
    shorts: set[str] = set()
    orders: set[int] = set()

    for module in modules:
        name = module.get("name", "<unnamed>")
        if not NAME_RE.match(name):
            errors.append(f"{name}: name must match {NAME_RE.pattern}")
        if name in names:
            errors.append(f"duplicate module name: {name}")
        if name in reserved_names or name in contract_map:
            errors.append(f"{name}: name is reserved by Photon Renderer")
        names.add(name)

        short = module.get("short", "")
        if not short:
            errors.append(f"{name}: missing short name")
        elif short in shorts:
            errors.append(f"{name}: duplicate short name {short}")
        elif short in reserved_shorts:
            errors.append(f"{name}: include root cyber/{short}/ is reserved")
        elif name != f"cyber_{short}":
            errors.append(f"{name}: short name must be the name without the cyber_ prefix")
        shorts.add(short)

        if module.get("domain") not in doms:
            errors.append(f"{name}: unknown domain {module.get('domain')!r}")
        if module.get("status") not in VALID_STATUS:
            errors.append(f"{name}: invalid status {module.get('status')!r}")
        if module.get("kind") not in VALID_KINDS:
            errors.append(f"{name}: invalid kind {module.get('kind')!r}")
        if not MILESTONE_RE.match(str(module.get("milestone", ""))):
            errors.append(f"{name}: milestone must look like M<number>")

        layer = module.get("layer")
        order = module.get("order")
        if not isinstance(layer, int) or layer < 5:
            errors.append(f"{name}: layer must be an integer >= 5 (0..4 belong to Photon)")
        if not isinstance(order, int) or order < ENGINE_ORDER_MIN:
            errors.append(f"{name}: order must be an integer >= {ENGINE_ORDER_MIN}")
        elif order in orders:
            errors.append(f"{name}: duplicate order {order}")
        else:
            orders.add(order)

        expected_api = f"include/cyber/{short}/"
        if module.get("public_api") != expected_api:
            errors.append(f"{name}: public_api must be {expected_api}")

        for key in ("purpose", "tests", "budgets"):
            if not str(module.get(key, "")).strip():
                errors.append(f"{name}: missing {key}")
        for key in ("invariants", "non_goals"):
            if not module.get(key):
                errors.append(f"{name}: missing {key}")

    # Layers must be monotonic with order so the two never disagree.
    ordered = sorted((m for m in modules if isinstance(m.get("order"), int)), key=lambda m: m["order"])
    for previous, current in zip(ordered, ordered[1:]):
        if isinstance(previous.get("layer"), int) and isinstance(current.get("layer"), int):
            if current["layer"] < previous["layer"]:
                errors.append(
                    f"{current['name']}: layer {current['layer']} is below {previous['name']} "
                    f"(layer {previous['layer']}) despite a higher order"
                )

    errors.extend(validate_dependencies(manifest))
    errors.extend(validate_acyclic(modules))
    errors.extend(validate_programs(manifest))
    return errors


def check_dependency(manifest: dict, owner: str, owner_domain: str, owner_order: int | None, dep: str) -> str | None:
    """Return an error string if `owner` may not depend on `dep`, else None."""
    engine = engine_modules(manifest)
    externals = external_modules(manifest)
    contract_map = contracts(manifest)
    doms = domains(manifest)

    if dep == owner:
        return f"{owner}: cannot depend on itself"
    if dep in contract_map:
        if not visibility_admits(contract_map[dep]["visibility"], owner_domain, manifest):
            return f"{owner}: contract {dep} is not visible to the {owner_domain} domain"
        return None
    if dep in externals:
        visibility = externals[dep]["visibility"]
        if not visibility_admits(visibility, owner_domain, manifest):
            return (
                f"{owner}: Photon module {dep} has visibility '{visibility}' and may not be "
                f"used from the {owner_domain} domain"
            )
        return None
    if dep not in engine:
        return f"{owner}: unknown dependency {dep}"

    target = engine[dep]
    allowed_domains = doms.get(owner_domain, {}).get("may_depend_on", [])
    if target["domain"] not in allowed_domains:
        return f"{owner} ({owner_domain}) may not depend on {dep} ({target['domain']})"
    if owner_order is not None and target["order"] >= owner_order:
        return (
            f"{owner} (order {owner_order}) depends on {dep} (order {target['order']}); "
            "dependencies must point downward"
        )
    return None


def validate_dependencies(manifest: dict) -> list[str]:
    errors: list[str] = []
    for module in manifest.get("modules", []):
        name = module["name"]
        seen: set[str] = set()
        for dep in module.get("depends", []):
            if dep in seen:
                errors.append(f"{name}: dependency {dep} listed twice")
            seen.add(dep)
            error = check_dependency(manifest, name, module.get("domain", ""), module.get("order"), dep)
            if error:
                errors.append(error)
        for forbidden in module.get("forbidden", []):
            if forbidden in module.get("depends", []):
                errors.append(f"{name}: dependency {forbidden} is also listed as forbidden")
    return errors


def validate_acyclic(modules: list[dict]) -> list[str]:
    by_name = {module["name"]: module for module in modules}
    state: dict[str, int] = {}
    errors: list[str] = []

    def visit(name: str, stack: list[str]) -> None:
        if state.get(name) == 1:
            errors.append("dependency cycle: " + " -> ".join(stack + [name]))
            return
        if state.get(name) == 2:
            return
        state[name] = 1
        for dep in by_name[name].get("depends", []):
            if dep in by_name:
                visit(dep, stack + [name])
        state[name] = 2

    for module in modules:
        visit(module["name"], [])
    return errors


def validate_programs(manifest: dict) -> list[str]:
    errors: list[str] = []
    doms = domains(manifest)
    seen: set[str] = set()
    module_names = set(engine_modules(manifest))
    for program in manifest.get("programs", []):
        name = program.get("name", "<unnamed>")
        if not NAME_RE.match(name):
            errors.append(f"program {name}: name must match {NAME_RE.pattern}")
        if name in seen or name in module_names:
            errors.append(f"program {name}: name collides with another program or module")
        seen.add(name)
        if program.get("domain") not in doms:
            errors.append(f"program {name}: unknown domain {program.get('domain')!r}")
            continue
        if program.get("status") not in VALID_STATUS:
            errors.append(f"program {name}: invalid status {program.get('status')!r}")
        if not program.get("purpose"):
            errors.append(f"program {name}: missing purpose")
        for dep in program.get("depends", []):
            error = check_dependency(manifest, f"program {name}", program["domain"], None, dep)
            if error:
                errors.append(error)
    return errors


# --------------------------------------------------------------------------- #
# CMake and source validation
# --------------------------------------------------------------------------- #


def find_call_block(text: str, call: str) -> str | None:
    match = re.search(rf"\b{re.escape(call)}\s*\(", text)
    if not match:
        return None
    depth = 0
    for index in range(match.end() - 1, len(text)):
        char = text[index]
        if char == "(":
            depth += 1
        elif char == ")":
            depth -= 1
            if depth == 0:
                return text[match.end() : index]
    return None


def parse_keyword_values(block: str, keyword: str) -> list[str]:
    values: list[str] = []
    collecting = False
    for token in block.split():
        if token in CMAKE_KEYWORDS:
            collecting = token == keyword
            continue
        if collecting:
            values.append(token)
    return values


def resolve_target(manifest: dict, token: str) -> str | None:
    """Map a CMake dependency token (short, cyber_short, or contract) to a manifest name."""
    if token in contracts(manifest):
        return token
    if token == "graphics_api":
        return "cybergraphics_api"
    name = token if token.startswith("cyber_") else f"cyber_{token}"
    if name in engine_modules(manifest) or name in external_modules(manifest):
        return name
    for module in external_modules(manifest).values():
        if module["short"] == token:
            return module["name"]
    return None


def validate_cmake(manifest: dict) -> list[str]:
    errors: list[str] = []
    for name, module in engine_modules(manifest).items():
        cmake = module_dir(manifest, module) / "CMakeLists.txt"
        if module["status"] == "planned":
            if cmake.exists():
                errors.append(f"{name}: planned module must not have a CMakeLists.txt yet")
            continue
        if not cmake.exists():
            errors.append(f"{name}: {module['status']} module is missing CMakeLists.txt")
            continue

        text = cmake.read_text(encoding="utf-8")
        block = find_call_block(text, "cyber_engine_add_module")
        if block is None:
            errors.append(f"{name}: CMakeLists.txt does not call cyber_engine_add_module")
            continue

        declared_name = parse_keyword_values(block, "NAME")
        if declared_name != [module["short"]]:
            errors.append(f"{name}: cyber_engine_add_module NAME must be {module['short']}")
        declared_domain = parse_keyword_values(block, "DOMAIN")
        if declared_domain != [module["domain"]]:
            errors.append(f"{name}: cyber_engine_add_module DOMAIN must be {module['domain']}")
        declared_layer = parse_keyword_values(block, "LAYER")
        if declared_layer != [str(module["layer"])]:
            errors.append(f"{name}: cyber_engine_add_module LAYER must be {module['layer']}")

        allowed = set(module.get("depends", []))
        for keyword in ("DEPENDS", "PRIVATE_DEPS"):
            for token in parse_keyword_values(block, keyword):
                resolved = resolve_target(manifest, token)
                if resolved is None:
                    errors.append(f"{name}: CMake {keyword} unknown target {token}")
                elif resolved not in allowed:
                    errors.append(f"{name}: CMake {keyword} {token} is not declared in the manifest")

        for match in re.finditer(r"target_link_libraries\s*\(([^)]*)\)", text):
            for alias in re.findall(r"cyber::([A-Za-z0-9_]+)", match.group(1)):
                resolved = resolve_target(manifest, alias)
                if resolved is None:
                    errors.append(f"{name}: links unknown cyber::{alias}")
                elif resolved not in allowed:
                    errors.append(f"{name}: links cyber::{alias} but the manifest does not declare it")
    return errors


def include_owner(manifest: dict, root_name: str) -> str | None:
    if root_name == "engine":
        return "engine"
    for module in engine_modules(manifest).values():
        if module["short"] == root_name:
            return module["name"]
    for module in external_modules(manifest).values():
        if module["short"] == root_name:
            return module["name"]
    return None


def validate_includes(manifest: dict) -> list[str]:
    errors: list[str] = []
    include_re = re.compile(r'^\s*#\s*include\s*[<"](cyber/[A-Za-z0-9_]+|cybergraphics)/')

    for name, module in engine_modules(manifest).items():
        declared = set(module.get("depends", []))
        base = module_dir(manifest, module)
        roots = [base / "include" / "cyber" / module["short"], base / "src", base / "tests"]
        for root in roots:
            is_test_root = root.name == "tests"
            if not root.exists():
                continue
            for path in root.rglob("*"):
                if path.suffix not in SOURCE_SUFFIXES:
                    continue
                text = path.read_text(encoding="utf-8", errors="replace")
                for line_no, line in enumerate(text.splitlines(), start=1):
                    match = include_re.match(line)
                    if not match:
                        continue
                    where = f"{path.relative_to(ROOT)}:{line_no}"
                    token = match.group(1)
                    if token == "cybergraphics":
                        if "cybergraphics_api" not in declared:
                            errors.append(f"{name}: {where} includes cybergraphics/ without declaring cybergraphics_api")
                        continue
                    root_name = token.split("/")[1]
                    if root_name == module["short"]:
                        continue
                    if root_name == "engine_test":
                        if not is_test_root:
                            errors.append(f"{name}: {where} includes the test runner outside tests/")
                        continue
                    owner = include_owner(manifest, root_name)
                    if owner == "engine":
                        continue
                    if owner is None:
                        errors.append(f"{name}: {where} includes unknown header root {token}")
                    elif owner not in declared:
                        errors.append(f"{name}: {where} includes {token} but does not declare {owner}")
    return errors


def run_checks(manifest: dict) -> list[str]:
    errors = validate_manifest(manifest)
    errors.extend(validate_cmake(manifest))
    errors.extend(validate_includes(manifest))
    return errors


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--quiet", action="store_true", help="only print failures")
    args = parser.parse_args()

    manifest = load_manifest()
    errors = run_checks(manifest)
    if errors:
        print("Layer check failed:", file=sys.stderr)
        for error in errors:
            print(f"  - {error}", file=sys.stderr)
        return 1
    if not args.quiet:
        print(
            f"Layer check passed: {len(manifest['modules'])} modules, "
            f"{len(manifest.get('programs', []))} programs, "
            f"{len(external_modules(manifest))} Photon modules reserved."
        )
    return 0


if __name__ == "__main__":
    sys.exit(main())
