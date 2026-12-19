"""Create a standard BPS delta against the clean SLES-03936 raw track."""
import hashlib
import json
from pathlib import Path
import struct
import zlib

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "builds/tracker-patch"
SOURCE = ROOT / "extracted/dw2003.bin"
TARGET = ROOT / "builds/patched/Digimon World 2003 (E) [SLES-03936].bin"
PATCH = "DigiTracker.bps"
PAL_HASH = "fb70dc9a995aed628cf515cabc87c7b14e5142559076ec394dfe793ec3e26a04"
# The entire sector containing the EU video settings must remain untouched.
VIDEO_SECTOR = 178 * 2352
BLOCK = 1 << 20
ANCHOR = 12


def number(value):
    """BPS uses a biased base-128 integer with bit 7 set on the final byte."""
    if value < 0:
        raise ValueError("Negative BPS number")
    data = bytearray()
    while value >= 128:
        data.append(value & 127)
        value = (value >> 7) - 1
    data.append(value | 128)
    return data


class Delta:
    def __init__(self, size, target_size, prefix):
        self.data = bytearray(b"BPS1") + number(size) + number(target_size) + number(0)
        self.source_cursor = 0
        self.run = 0
        self.prefix = prefix
        self.index = None
        self.literal_bytes = 0

    def flush(self):
        if self.run:
            self.data += number((self.run - 1) << 2)
            self.run = 0

    def literals(self, value):
        if value:
            self.flush()
            self.data += number(((len(value) - 1) << 2) | 1)
            self.data += value
            self.literal_bytes += len(value)

    def copy(self, offset, size):
        self.flush()
        diff = offset - self.source_cursor
        self.data += number(((size - 1) << 2) | 2)
        self.data += number((abs(diff) << 1) | (diff < 0))
        self.source_cursor = offset + size

    def block(self, old, new):
        if old == new:
            self.run += len(new)
            return
        # Copy existing code, evolution rules and portrait mappings from the
        # user's disc. These ranges cover FIELDSTG, STFGTREP, STGDGLAB and STSTATUS.
        if self.index is None:
            self.index = {}
            for start, count in ((560, 50), (795, 13), (808, 27), (903, 50)):
                for pos in range(start * 2352, (start + count) * 2352 - ANCHOR + 1):
                    self.index[self.prefix[pos:pos+ANCHOR]] = pos
        i = pending = 0
        while i < len(new):
            if i < len(old) and old[i] == new[i]:
                end = i + 1
                while end < len(old) and end < len(new) and old[end] == new[end]:
                    end += 1
                if end - i >= 4:
                    self.literals(new[pending:i])
                    self.run += end - i
                    pending = i = end
                    continue
            pos = self.index.get(new[i:i+ANCHOR])
            if pos is not None:
                size = ANCHOR
                while i+size < len(new) and pos+size < len(self.prefix) and new[i+size] == self.prefix[pos+size]:
                    size += 1
                self.literals(new[pending:i])
                self.copy(pos, size)
                pending = i = i + size
            else:
                i += 1
        self.literals(new[pending:])

    def finish(self, src_crc, dst_crc):
        self.flush()
        self.data += struct.pack("<II", src_crc, dst_crc)
        self.data += struct.pack("<I", zlib.crc32(self.data))
        return self.data


def main():
    with SOURCE.open("rb") as src, TARGET.open("rb") as dst:
        prefix = src.read(3 * BLOCK)
        dst.seek(VIDEO_SECTOR)
        if dst.read(2352) != prefix[VIDEO_SECTOR:VIDEO_SECTOR+2352]:
            raise ValueError("The build changes the original video sector. Restore the EU settings first.")
        dst.seek(0)
        delta = Delta(SOURCE.stat().st_size, TARGET.stat().st_size, prefix)
        src_hash, dst_hash = hashlib.sha256(), hashlib.sha256()
        other_sectors = hashlib.sha256()
        src_crc = dst_crc = 0
        offset = 0
        while True:
            old = prefix[offset:offset+BLOCK] if offset < len(prefix) else src.read(BLOCK)
            new = dst.read(BLOCK)
            if not new and not old:
                break
            src_hash.update(old)
            dst_hash.update(new)
            if offset == 0:
                other_sectors.update(new[:VIDEO_SECTOR])
                other_sectors.update(new[VIDEO_SECTOR + 2352:])
            else:
                other_sectors.update(new)
            src_crc = zlib.crc32(old, src_crc)
            dst_crc = zlib.crc32(new, dst_crc)
            delta.block(old, new)
            offset += BLOCK
    if src_hash.hexdigest() != PAL_HASH or src_crc != 0x007df18e:
        raise ValueError("Source does not match the clean European raw track")
    expected = json.loads((ROOT / "reports/tracker-package.json").read_text())["bin_sha256"]
    if dst_hash.hexdigest() != expected:
        raise ValueError("Target does not match the verified tracker package")
    data = delta.finish(src_crc, dst_crc)
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / PATCH).write_bytes(data)
    info = {"file": PATCH, "patch_bytes": len(data), "literal_bytes": delta.literal_bytes,
            "patch_sha256": hashlib.sha256(data).hexdigest(), "source_sha256": PAL_HASH,
            "target_sha256": expected, "source_crc32": f"{src_crc:08x}", "target_crc32": f"{dst_crc:08x}",
            "target_except_video_sector_sha256": other_sectors.hexdigest(),
            "source_bytes": SOURCE.stat().st_size, "target_bytes": TARGET.stat().st_size}
    (ROOT / "reports/tracker-patch.json").write_text(json.dumps(info, indent=2) + "\n")
    print(json.dumps(info, indent=2))


if __name__ == "__main__":
    main()
