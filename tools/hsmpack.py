#!/usr/bin/env python3
"""Pack a .hsmclone recording to a .hsmpack (about a third of the size, to keep or send), or unpack one back; and unpack a
.hsmclone whose blocks are packed (Fetch 0.4.0 on, compress=1) for an older Fetch, or pack one's blocks so.

A .hsmpack holds the .hsmclone's bytes exactly (shared/clone/hsm_clone_pack.h): "HSMPACK1", u32 method (1: raw deflate), u32
CRC-32 of the bytes, u64 how many, then the deflate stream. Fetch from the release that added it reads a .hsmpack where there is
no .hsmclone; an older Fetch reads only the .hsmclone, so unpack a pack for it. A recording holds one person's play: keep it out
of the repository.
  hsmpack.py pack FILE.hsmclone [OUT.hsmpack]
  hsmpack.py unpack FILE.hsmpack [OUT.hsmclone]
  hsmpack.py check FILE.hsmclone FILE.hsmpack     (the pack unpacks to exactly the file)
  hsmpack.py unblock FILE.hsmclone [OUT.hsmclone]  (its Packed blocks expanded: what a Fetch before 0.4.0 plays)
  hsmpack.py blocks FILE.hsmclone [OUT.hsmclone]   (packed in Packed blocks, as 0.4.0's Pack old recordings does)
A Fetch before 0.4.0 skips Packed blocks, so it refuses a recording made with compress=1: send it an unblocked copy (or the one
the menu kept in Clones/unpacked/).
"""
import os, struct, sys, zlib

MAGIC = b"HSMPACK1"
DEFLATE = 1
MAX_FILE = 1 << 30   # shared/clone/hsm_clone.h kMaxFile


def pack(data):
    c = zlib.compressobj(9, zlib.DEFLATED, -15)
    return MAGIC + struct.pack("<IIQ", DEFLATE, zlib.crc32(data), len(data)) + c.compress(data) + c.flush()


def unpack(blob):
    """The bytes a pack holds; ValueError when it is not one, or is damaged."""
    if len(blob) < 24 or blob[:8] != MAGIC:
        raise ValueError("not a .hsmpack")
    method, crc, size = struct.unpack("<IIQ", blob[8:24])
    if method != DEFLATE:
        raise ValueError("packed in a way this tool does not know")
    if size > MAX_FILE:
        raise ValueError("too big")
    d = zlib.decompressobj(-15)
    try:
        out = d.decompress(blob[24:], size + 1)
    except zlib.error:
        raise ValueError("damaged")
    if not d.eof or len(out) != size or zlib.crc32(out) != crc:
        raise ValueError("damaged")
    return out


# Packed blocks (Fetch 0.4.0 on, shared/clone/hsm_clone_pack.h "Packed blocks"): a .hsmclone whose runs of blocks are each
# deflated into one block of kind 9. Payload: u32 method (1: raw deflate), u32 CRC-32 of the run, u32 its length, the stream.
# Expanding each where it stands gives exactly the file a Fetch before 0.4.0 wrote, and plays.
PACKED, RUN_DEFLATE, RUN_HEADER = 9, 1, 12
HEADER_LEN = 16
MAX_BLOCK = 64 << 20   # shared/clone/hsm_clone.h kMaxBlock
PACK_RUN = 1 << 20     # hsm_clone_pack.h kPackRun


def _header():
    import hsmclone   # here, not at the top: hsmclone imports this file
    return hsmclone.header()


def _whole(data, p):
    """The whole size of the block at p, as Fetch reads one; 0 when it is cut short, too long, or its CRC is wrong."""
    if len(data) - p < 9:
        return 0
    n = struct.unpack_from("<I", data, p + 1)[0]
    if n > MAX_BLOCK or len(data) - p - 9 < n or struct.unpack_from("<I", data, p + 5 + n)[0] != zlib.crc32(data[p + 5:p + 5 + n]):
        return 0
    return n + 9


def _whole_run(run):
    p = 0
    while p < len(run):
        b = _whole(run, p)
        if not b or run[p] == PACKED:
            return False
        p += b
    return True


def has_packed(data):
    """Whether a recording has a Packed block (block heads only)."""
    if data[:HEADER_LEN] != _header():
        return False
    p = HEADER_LEN
    while len(data) - p >= 9:
        if data[p] == PACKED:
            return True
        n = struct.unpack_from("<I", data, p + 1)[0]
        if len(data) - p - 9 < n:
            break
        p += n + 9
    return False


def expand(data, max_size=MAX_FILE):
    """A recording with each Packed block replaced by the run it holds (ExpandRecording): to the first bad block, as Fetch reads
    it. ValueError when it is not a recording of this version, or too big."""
    if data[:HEADER_LEN] != _header():
        raise ValueError("not a clone file of this version")
    out, p = bytearray(data[:HEADER_LEN]), HEADER_LEN
    while True:
        b = _whole(data, p)
        if not b:
            break
        if data[p] != PACKED:
            if len(out) + b > max_size:
                raise ValueError("too big")
            out += data[p:p + b]
            p += b
            continue
        q, n = p + 5, b - 9
        if n < RUN_HEADER or struct.unpack_from("<I", data, q)[0] != RUN_DEFLATE:
            break
        crc, size = struct.unpack_from("<II", data, q + 4)
        if len(out) + size > max_size:
            raise ValueError("too big")
        d = zlib.decompressobj(-15)
        try:
            run = d.decompress(data[q + RUN_HEADER:q + n], size + 1)
        except zlib.error:
            break
        if len(run) != size or zlib.crc32(run) != crc or not _whole_run(run):
            break
        out += run
        p += b
    return bytes(out)


def _pack_run(run):
    c = zlib.compressobj(9, zlib.DEFLATED, -15)
    z = c.compress(run) + c.flush()
    if len(z) + RUN_HEADER + 9 >= len(run) or len(z) + RUN_HEADER > MAX_BLOCK:
        return bytes(run)
    payload = struct.pack("<III", RUN_DEFLATE, zlib.crc32(run), len(run)) + z
    return struct.pack("<BI", PACKED, len(payload)) + payload + struct.pack("<I", zlib.crc32(payload))


def pack_blocks(data):
    """A recording packed the way Fetch 0.4.0 packs an old one (PackRecording): its header, then what Fetch reads of it, in runs of
    up to 1 MB, each one Packed block. A Packed block goes as it is. ValueError when it is not a recording of this version."""
    if data[:HEADER_LEN] != _header():
        raise ValueError("not a clone file of this version")
    out, run, p = bytearray(data[:HEADER_LEN]), bytearray(), HEADER_LEN

    def flush():
        nonlocal run
        if run:
            out.extend(_pack_run(run))
            run = bytearray()

    while True:
        b = _whole(data, p)
        if not b:
            break
        if data[p] == PACKED or b > PACK_RUN:
            flush()
            out += data[p:p + b]
        else:
            if len(run) + b > PACK_RUN:
                flush()
            run += data[p:p + b]
        p += b
    flush()
    return bytes(out)


def _out(path, old, new):
    return path[: -len(old)] + new if path.endswith(old) else path + new


def main(argv):
    if len(argv) < 2 or argv[0] not in ("pack", "unpack", "check", "unblock", "blocks"):
        print(__doc__, file=sys.stderr)
        return 2
    cmd, src = argv[0], argv[1]
    with open(src, "rb") as f:
        blob = f.read()
    try:
        if cmd == "check":
            if len(argv) < 3:
                print(__doc__, file=sys.stderr)
                return 2
            with open(argv[2], "rb") as f:
                ok = unpack(f.read()) == blob
            print(f"{argv[2]}: {'unpacks to' if ok else 'differs from'} {src}")
            return 0 if ok else 1
        if cmd == "pack":
            out, dst = pack(blob), argv[2] if len(argv) > 2 else _out(src, ".hsmclone", ".hsmpack")
        elif cmd == "unblock":
            out, dst = expand(blob), argv[2] if len(argv) > 2 else _out(src, ".hsmclone", "-unpacked.hsmclone")
        elif cmd == "blocks":
            out, dst = pack_blocks(blob), argv[2] if len(argv) > 2 else _out(src, ".hsmclone", "-packed.hsmclone")
            if expand(out) != expand(blob):
                raise ValueError("did not pack true")
        else:
            out, dst = unpack(blob), argv[2] if len(argv) > 2 else _out(src, ".hsmpack", ".hsmclone")
    except ValueError as e:
        print(f"{src}: {e}", file=sys.stderr)
        return 1
    if os.path.exists(dst):
        print(f"{dst} is there already; nothing written", file=sys.stderr)
        return 1
    with open(dst, "wb") as f:
        f.write(out)
    print(f"{src} ({len(blob)} bytes) -> {dst} ({len(out)} bytes)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
