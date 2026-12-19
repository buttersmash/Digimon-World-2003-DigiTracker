"""Package the rebuilt tracker into a new BIN/CUE and verify the resulting disc."""
import hashlib
import json
import math
from pathlib import Path
import re
import shutil
import struct
import sys

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "source/tools"))
from patch_disc import files, encode, SECTOR, USER_DATA, DATA_SIZE

BUILD = ROOT / "source/build/eu"
OUTPUT = ROOT / "builds/patched"


def sector(stream, lba):
    stream.seek(lba * SECTOR)
    data = stream.read(SECTOR)
    if len(data) != SECTOR:
        raise ValueError(f"Short sector {lba}")
    return bytearray(data)


def write_sector(stream, lba, raw):
    encode(raw)
    stream.seek(lba * SECTOR)
    stream.write(raw)


def write_file(stream, lba, data):
    for i in range(math.ceil(len(data) / DATA_SIZE)):
        raw = sector(stream, lba + i)
        if raw[18] & 0x20:
            raise ValueError("Refusing to overwrite XA Form 2 data")
        chunk = data[i * DATA_SIZE:(i + 1) * DATA_SIZE]
        raw[USER_DATA:USER_DATA + DATA_SIZE] = chunk.ljust(DATA_SIZE, b"\0")
        write_sector(stream, lba + i, raw)


def read_file(stream, lba, length):
    return b"".join(bytes(sector(stream, lba + i)[USER_DATA:USER_DATA + DATA_SIZE])
                    for i in range(math.ceil(length / DATA_SIZE)))[:length]


def bcd(number):
    return (number // 10 << 4) | number % 10


def append_overlay(stream, lba, data):
    count = math.ceil(len(data) / DATA_SIZE)
    for i in range(count):
        raw = bytearray(SECTOR)
        raw[:12] = b"\0" + b"\xff" * 10 + b"\0"
        frames = lba + i + 150
        raw[12:16] = bytes((bcd(frames // 4500), bcd(frames // 75 % 60), bcd(frames % 75), 2))
        subheader = bytes((0, 0, 0x89 if i == count - 1 else 0x08, 0))
        raw[16:24] = subheader * 2
        chunk = data[i * DATA_SIZE:(i + 1) * DATA_SIZE]
        raw[USER_DATA:USER_DATA + DATA_SIZE] = chunk.ljust(DATA_SIZE, b"\0")
        write_sector(stream, lba + i, raw)


def patch_directory(stream, filename, new_lba, new_length):
    pvd = sector(stream, 16)[USER_DATA:USER_DATA + DATA_SIZE]
    pt_size, pt_lba = struct.unpack_from("<I", pvd, 132)[0], struct.unpack_from("<I", pvd, 140)[0]
    table = read_file(stream, pt_lba, pt_size)
    dirs = []
    pos = 0
    while pos < len(table):
        size = table[pos]
        extent = struct.unpack_from("<I", table, pos + 2)[0]
        parent = struct.unpack_from("<H", table, pos + 6)[0]
        name = table[pos + 8:pos + 8 + size].decode("ascii")
        path = "" if not dirs else (dirs[parent - 1][0] + "/" + name).strip("/")
        dirs.append((path, extent))
        pos += 8 + size + (size & 1)
    directory_lba = next(extent for path, extent in dirs if path == "AAA/PRO")
    directory_size = struct.unpack_from("<I", sector(stream, directory_lba), USER_DATA + 10)[0]
    changed = 0
    for index in range(math.ceil(directory_size / DATA_SIZE)):
        raw = sector(stream, directory_lba + index)
        pos = USER_DATA
        dirty = False
        while pos < USER_DATA + DATA_SIZE and raw[pos]:
            size = raw[pos]
            name = raw[pos + 33:pos + 33 + raw[pos + 32]]
            if name == (filename + ";1").encode("ascii"):
                raw[pos + 2:pos + 10] = struct.pack("<I", new_lba) + struct.pack(">I", new_lba)
                raw[pos + 10:pos + 18] = struct.pack("<I", new_length) + struct.pack(">I", new_length)
                changed += 1
                dirty = True
            pos += size
        if dirty:
            write_sector(stream, directory_lba + index, raw)
    if changed != 1:
        raise ValueError(f"Expected one {filename} directory record, found {changed}")


def main():
    layout = json.loads((ROOT / "reports/tracker-disc-location.json").read_text())
    locations = layout["overlays"]
    executable = (BUILD / "SLES_039.36").read_bytes()
    symbols = (BUILD / "main_syms.ld").read_text()
    for name, width, key in (("FILE_SECTORS", 4, "new_lba"), ("FILE_SECTOR_COUNTS", 2, "sectors")):
        address = int(re.search(rf"^{name} = (0x[0-9a-fA-F]+);", symbols, re.M)[1], 16)
        for program, location in locations.items():
            offset = address - 0x80010000 + 0x800 + location["file_index"] * width
            actual = int.from_bytes(executable[offset:offset + width], "little")
            if actual != location[key]:
                raise ValueError(f"Runtime {name} was not rebuilt for {program}")
    original = ROOT / "extracted/dw2003.bin"
    if original.stat().st_size != layout["source_sectors"] * SECTOR:
        raise ValueError("Supplied base disc changed")
    OUTPUT.mkdir(parents=True, exist_ok=True)
    disc = OUTPUT / "Digimon World 2003 (E) [SLES-03936].bin"
    cue = disc.with_suffix(".cue")
    shutil.copyfile(original, disc)
    changed = []
    with disc.open("r+b") as stream:
        before = {Path(name).as_posix(): value for name, value in files(stream).items()}
        candidates = [("SLES_039.36", BUILD / "SLES_039.36")]
        candidates += [("AAA/PRO/" + path.name, path) for path in sorted((BUILD / "AAA/PRO").glob("*.PRO"))]
        for name, path in candidates:
            data = path.read_bytes()
            lba, length = before[name]
            if name == "AAA/PRO/STGDGLAB.PRO" and read_file(stream, lba, length) != data:
                raise ValueError("The Digimon Lab must match the original disc")
            if name in locations:
                location = locations[name]
                if len(data) != location["overlay_bytes"] or math.ceil(len(data) / DATA_SIZE) != location["sectors"]:
                    raise ValueError(f"{name} size changed, rerun prepare-tracker-disc.py and rebuild")
                target = location["new_lba"]
                if target == lba and location["sectors"] <= math.ceil(length / DATA_SIZE):
                    write_file(stream, lba, data)
                elif target >= layout["source_sectors"]:
                    append_overlay(stream, target, data)
                else:
                    raise ValueError(f"Invalid overlay location for {name}")
                patch_directory(stream, path.name, target, len(data))
            else:
                if len(data) > length:
                    raise ValueError(f"Unexpected program growth: {name}")
                if read_file(stream, lba, length) == data:
                    continue
                write_file(stream, lba, data.ljust(length, b"\0"))
            changed.append(name)
        total = layout["total_sectors"]
        if stream.seek(0, 2) != total * SECTOR:
            raise ValueError("Incorrect disc length")
        for lba in range(16, 32):
            raw = sector(stream, lba)
            if raw[USER_DATA + 1:USER_DATA + 6] != b"CD001":
                break
            if raw[USER_DATA] in (1, 2):
                raw[USER_DATA + 80:USER_DATA + 88] = struct.pack("<I", total) + struct.pack(">I", total)
                write_sector(stream, lba, raw)
            if raw[USER_DATA] == 255:
                break
        after = {Path(name).as_posix(): value for name, value in files(stream).items()}
        checked = 0
        for name, path in candidates:
            lba, length = after[name]
            if name in locations and (lba, length) != (locations[name]["new_lba"], locations[name]["overlay_bytes"]):
                raise ValueError(f"Wrong ISO directory entry for {name}")
            actual = read_file(stream, lba, length)
            if actual != path.read_bytes().ljust(length, b"\0"):
                raise ValueError(f"Disc verification failed: {name}")
            for i in range(math.ceil(length / DATA_SIZE)):
                raw = sector(stream, lba + i)
                regenerated = bytearray(raw)
                encode(regenerated)
                if raw != regenerated:
                    raise ValueError(f"EDC/ECC validation failed: {name} sector {i}")
            checked += 1
    cue.write_text(f'FILE "{disc.name}" BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\n')
    report = {"disc": str(disc), "cue": str(cue), "programs_verified": checked,
              "changed_programs": changed, "overlays": locations,
              "validation": f"All {checked} programs read back from the packaged disc and all their sector EDC/ECC matched.",
              "bin_sha256": hashlib.file_digest(disc.open("rb"), "sha256").hexdigest()}
    (ROOT / "reports/tracker-package.json").write_text(json.dumps(report, indent=2) + "\n")
    print(f"Verified {checked} programs ({len(changed)} changed) including all sector checksums")


if __name__ == "__main__":
    main()
