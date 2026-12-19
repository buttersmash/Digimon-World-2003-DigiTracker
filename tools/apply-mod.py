"""Install the mod into a separate checkout of the supported EU decompilation."""
import hashlib
import json
import re
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
MOD = ROOT / "mod"
SOURCE = ROOT / "source"
REV = "791932b757b358bb8228f851ce96f4d22ae112dd"
STATE = ROOT / "reports/applied-mod.json"
GENERATED = "include/mods/tracker_disc.h"


def digest(text):
    return hashlib.sha256(text.encode("utf-8")).hexdigest()


def upstream(name, expected):
    # Read the pristine file even on repeat builds. Reject a different revision.
    data = subprocess.check_output(["git", "-C", str(SOURCE), "show", REV + ":" + name])
    text = data.decode("utf-8").replace("\r\n", "\n")
    if digest(text) != expected:
        raise SystemExit(f"Unexpected base for {name}. Check the decompilation revision.")
    return text.splitlines(keepends=True)


def apply_edits(original, edits):
    # Coordinates are one-based and refer to the original file. Work backwards.
    lines = original.copy()
    for edit in reversed(edits):
        i = edit["line"] - 1
        count = edit["remove"]
        insert = edit["insert"]
        if "column" in edit:
            start = edit["column"] - 1
            lines[i] = lines[i][:start] + insert + lines[i][start + count:]
        else:
            lines[i:i + count] = insert.splitlines(keepends=True)
    return "".join(lines)


def main():
    rev = subprocess.check_output(["git", "-C", str(SOURCE), "rev-parse", "HEAD"], text=True)
    if rev.strip() != REV:
        raise SystemExit(f"Expected a separate checkout at {REV} in source/")
    specs = json.loads((MOD / "integration.json").read_text(encoding="utf-8"))
    base = {name: upstream(name, spec["sha256"]) for name, spec in specs.items()}
    # Empty edits restore the original Lab when upgrading a prior installation.
    # The preflight below protects any unrelated edits in the checkout.
    output = {name: apply_edits(base[name], spec["edits"]) for name, spec in specs.items()}
    for folder in ("include", "src", "tests"):
        for path in (MOD / folder).rglob("*"):
            if path.suffix in (".h", ".c") and path.is_file():
                output[path.relative_to(MOD).as_posix()] = path.read_text(encoding="utf-8")

    # Reuse the local game's own tables instead of distributing copies.
    battle = base["src/battle/report/data/stfgtrep.c"]
    lab = base["src/menus/digimon_lab/lab.c"]
    output["src/shared/evolution_data.inc.c"] = (
        "/* The original unlock rules. Define EVOLUTION_TABLE before including. */\n"
        "Evolution EVOLUTION_TABLE[8][44] = {\n" + "".join(battle[684:1053])
    )
    entries = re.findall(r"\{\s*(0x[\dA-Fa-f]+),\s*(0x[\dA-Fa-f]+),", "".join(lab[264:317]))
    if len(entries) != 53 or int(entries[-1][0], 16) != 0:
        raise SystemExit("Unexpected portrait mapping in Lab source.")
    output["src/shared/tracker_portraits.inc.c"] = "".join(
        f"    {{ {ident}, {frame} }},\n" for ident, frame in entries
    )

    previous = json.loads(STATE.read_text(encoding="utf-8")) if STATE.exists() else {}
    pending = {}
    for name, text in output.items():
        path = SOURCE / name
        if not path.resolve().is_relative_to(SOURCE.resolve()):
            raise SystemExit(f"Destination outside source directory: {name}")
        if path.exists():
            current = path.read_text(encoding="utf-8")
            if current == text or (name == GENERATED and name in previous and "TRACKER_LAB_" not in current):
                continue
            if digest(current) not in (previous.get(name), specs.get(name, {}).get("sha256")):
                raise SystemExit(f"Local changes in {name}. Save them before applying the mod.")
        pending[path] = text

    for path, text in pending.items():
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(text.encode("utf-8"))
    STATE.parent.mkdir(parents=True, exist_ok=True)
    STATE.write_text(json.dumps({n: digest(t) for n, t in output.items()}, indent=2), encoding="utf-8")
    print(f"DigiTracker integrated. Updated {len(pending)} of {len(output)} files.")


if __name__ == "__main__":
    main()
