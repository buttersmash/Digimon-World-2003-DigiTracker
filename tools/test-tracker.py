"""Compile the tracker policy alongside the actual game unlock function."""
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parent.parent
source = (ROOT / "source/src/battle/report/growth.c").read_text()
start = source.index("s32 STFGTREP_learnDigimon(")
brace = source.index("{", start)
depth = 1
end = brace + 1
while depth:
    depth += (source[end] == "{") - (source[end] == "}")
    end += 1
out = ROOT / "reports/tracker-tests"
out.mkdir(parents=True, exist_ok=True)
(out / "unlock_reference.inc.c").write_text(source[start:end] + "\n")
executable = out / "evolution_tracker"
subprocess.run(["cc", "-std=c99", "-Wall", "-Wextra", "-Werror", "-DVERSION_EU=1", "-DSKIP_ASM",
                "-I" + str(ROOT / "source/include"), "-I" + str(ROOT / "source/src"),
                "-I" + str(out), str(ROOT / "source/tests/evolution_tracker.c"),
                "-o", str(executable)], check=True)
subprocess.run([str(executable)], check=True)
ui_executable = out / "tracker_ui"
subprocess.run(["cc", "-std=c99", "-Wall", "-Wextra", "-Werror", "-DVERSION_EU=1", "-DSKIP_ASM",
                "-I" + str(ROOT / "source/include"), "-I" + str(ROOT / "source/src"),
                str(ROOT / "source/tests/tracker_ui.c"), "-o", str(ui_executable)], check=True)
subprocess.run([str(ui_executable)], check=True)
