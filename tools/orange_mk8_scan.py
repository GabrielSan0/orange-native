#!/usr/bin/env python3
"""
Orange Native — Wii U Mario Kart 8 (sead / Yaz0 / SARC / BFRES / BFSHA / GX2) Shader Scanner.

Scans a user's LOCAL legal Wii U game dump folder (`content/`) to locate every GX2
(`Gfx2`) shader container embedded in `.gsh`, `.bfsha`, `.bfres`, or Yaz0-compressed
SARC (`.szs` / `.sarc`) archives, and writes a manifest TSV (paths & container counts only,
never copying game assets).

Usage:
    python tools/orange_mk8_scan.py <path-to-mk8-content-dir> [--out shader_manifest.tsv]
"""

from __future__ import annotations

import argparse
import hashlib
import os
import struct
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import Iterator, List, Tuple


YAZ0_MAGIC = b"Yaz0"
SARC_MAGIC = b"SARC"
GFX2_MAGIC = b"Gfx2"


@dataclass
class ShaderHit:
    rel_path: str
    inner_path: str
    offset: int
    gfx2_blocks: int
    vs_count: int
    ps_count: int
    gs_count: int
    digest16: str


def decompress_yaz0(data: bytes) -> bytes:
    """Fast pure-Python Nintendo Yaz0 decompressor (big-endian Wii U header)."""
    if len(data) < 16 or data[:4] != YAZ0_MAGIC:
        return data
    uncompressed_size = struct.unpack_from(">I", data, 4)[0]
    out = bytearray(uncompressed_size)
    src = 16
    dst = 0
    src_len = len(data)
    group_header = 0
    valid_bits = 0

    while dst < uncompressed_size and src < src_len:
        if valid_bits == 0:
            group_header = data[src]
            src += 1
            valid_bits = 8
        if group_header & 0x80:
            out[dst] = data[src]
            src += 1
            dst += 1
        else:
            if src + 1 >= src_len:
                break
            b1 = data[src]
            b2 = data[src + 1]
            src += 2
            dist = ((b1 & 0x0F) << 8) | b2
            copy_src = dst - (dist + 1)
            n = b1 >> 4
            if n == 0:
                if src >= src_len:
                    break
                n = data[src] + 0x12
                src += 1
            else:
                n += 2
            if copy_src < 0:
                break
            for _ in range(n):
                if dst >= uncompressed_size:
                    break
                out[dst] = out[copy_src]
                copy_src += 1
                dst += 1
        group_header = (group_header << 1) & 0xFF
        valid_bits -= 1

    return bytes(out[:dst])


def iter_sarc_entries(data: bytes) -> Iterator[Tuple[str, bytes]]:
    """Iterates entries of a Wii U big-endian (or Switch little-endian) SARC archive."""
    if len(data) < 0x20 or data[:4] != SARC_MAGIC:
        return
    bom = data[6:8]
    endian = ">" if bom == b"\xfe\xff" else "<"
    header_len = struct.unpack_from(endian + "H", data, 4)[0]
    data_offset = struct.unpack_from(endian + "I", data, 12)[0]

    sfat_off = header_len
    if sfat_off + 12 > len(data) or data[sfat_off : sfat_off + 4] != b"SFAT":
        return
    sfat_hdr_len, node_count = struct.unpack_from(endian + "HH", data, sfat_off + 4)
    nodes_off = sfat_off + sfat_hdr_len
    sfnt_off = nodes_off + node_count * 16
    if sfnt_off + 8 > len(data) or data[sfnt_off : sfnt_off + 4] != b"SFNT":
        return
    sfnt_hdr_len = struct.unpack_from(endian + "H", data, sfnt_off + 4)[0]
    names_base = sfnt_off + sfnt_hdr_len

    for i in range(node_count):
        off = nodes_off + i * 16
        if off + 16 > len(data):
            break
        _name_hash, file_attrs, start, end = struct.unpack_from(endian + "IIII", data, off)
        has_name = (file_attrs & 0x01000000) != 0
        if has_name:
            name_rel = (file_attrs & 0x00FFFFFF) * 4
            name_start = names_base + name_rel
            name_end = data.find(b"\x00", name_start)
            name = data[name_start:name_end].decode("utf-8", errors="replace") if name_end != -1 else f"entry_{i}"
        else:
            name = f"entry_{i}"
        abs_start = data_offset + start
        abs_end = data_offset + end
        if 0 <= abs_start <= abs_end <= len(data):
            yield name, data[abs_start:abs_end]


def scan_gfx2_blocks(blob: bytes) -> List[Tuple[int, int, int, int, int, str]]:
    """
    Finds Wii U GX2 (`Gfx2`) shader containers inside `blob`.
    GX2 block types (big-endian `BLK{` headers):
      - 3: Vertex shader header, 5: Vertex shader program
      - 6: Pixel shader header, 7: Pixel shader program
      - 8: Geometry shader header, 9: Geometry shader program
    """
    results: List[Tuple[int, int, int, int, int, str]] = []
    pos = 0
    blob_len = len(blob)

    while True:
        idx = blob.find(GFX2_MAGIC, pos)
        if idx == -1 or idx + 32 > blob_len:
            break

        hdr_size = struct.unpack_from(">I", blob, idx + 4)[0]
        if hdr_size < 32 or hdr_size > 256:
            pos = idx + 4
            continue

        cur = idx + hdr_size
        blocks = 0
        vs_cnt = 0
        ps_cnt = 0
        gs_cnt = 0
        hasher = hashlib.sha256()

        while cur + 32 <= blob_len and blob[cur : cur + 4] == b"BLK{":
            blk_hdr_size, _maj, _min, blk_type, data_size = struct.unpack_from(">IIIII", blob, cur + 4)
            if blk_hdr_size < 32 or cur + blk_hdr_size + data_size > blob_len:
                break
            blocks += 1
            payload_start = cur + blk_hdr_size
            payload_end = payload_start + data_size
            if blk_type == 5:
                vs_cnt += 1
                hasher.update(blob[payload_start:payload_end])
            elif blk_type == 7:
                ps_cnt += 1
                hasher.update(blob[payload_start:payload_end])
            elif blk_type == 9:
                gs_cnt += 1
                hasher.update(blob[payload_start:payload_end])
            cur = payload_end
            if blk_type == 1:  # End-of-file block
                break

        if blocks > 0 and (vs_cnt + ps_cnt + gs_cnt) > 0:
            results.append((idx, blocks, vs_cnt, ps_cnt, gs_cnt, hasher.hexdigest()[:16]))
            pos = max(cur, idx + 4)
        else:
            pos = idx + 4

    return results


def scan_blob(rel_path: str, inner_path: str, data: bytes, depth: int = 0) -> List[ShaderHit]:
    hits: List[ShaderHit] = []
    if depth > 4 or len(data) < 16:
        return hits

    if data[:4] == YAZ0_MAGIC:
        data = decompress_yaz0(data)

    if data[:4] == SARC_MAGIC:
        for name, sub in iter_sarc_entries(data):
            child = f"{inner_path}/{name}" if inner_path else name
            hits.extend(scan_blob(rel_path, child, sub, depth + 1))
        return hits

    for off, blocks, vs_c, ps_c, gs_c, digest16 in scan_gfx2_blocks(data):
        hits.append(ShaderHit(rel_path, inner_path, off, blocks, vs_c, ps_c, gs_c, digest16))
    return hits


def scan_directory(root: Path) -> List[ShaderHit]:
    all_hits: List[ShaderHit] = []
    exts = {".szs", ".sarc", ".bfres", ".bfsha", ".gsh", ".ptcl", ".sharcb"}
    for dirpath, _dirnames, filenames in os.walk(root):
        for fname in sorted(filenames):
            p = Path(dirpath) / fname
            if p.suffix.lower() not in exts:
                continue
            rel = p.relative_to(root).as_posix()
            try:
                raw = p.read_bytes()
            except OSError:
                continue
            all_hits.extend(scan_blob(rel, "", raw))
    return all_hits


def main(argv: List[str]) -> int:
    parser = argparse.ArgumentParser(description="Orange Native Wii U GX2/MK8 Shader Scanner")
    parser.add_argument("content_dir", type=Path, help="Local extracted Wii U content/ directory")
    parser.add_argument("--out", type=Path, default=None, help="Optional output TSV manifest path")
    args = parser.parse_args(argv)

    if not args.content_dir.is_dir():
        print(f"Error: directory not found: {args.content_dir}", file=sys.stderr)
        return 1

    hits = scan_directory(args.content_dir)
    total_vs = sum(h.vs_count for h in hits)
    total_ps = sum(h.ps_count for h in hits)
    total_gs = sum(h.gs_count for h in hits)
    unique_digests = len({h.digest16 for h in hits})

    print(
        f"[Orange Native Scanner] Containers: {len(hits)} (unique: {unique_digests}) | "
        f"VS: {total_vs} | PS: {total_ps} | GS: {total_gs}"
    )

    if args.out:
        with args.out.open("w", encoding="utf-8", newline="\n") as f:
            f.write("# rel_path\tinner_path\toffset\tblocks\tvs\tps\tgs\tdigest16\n")
            for h in hits:
                f.write(
                    f"{h.rel_path}\t{h.inner_path}\t0x{h.offset:x}\t{h.gfx2_blocks}\t"
                    f"{h.vs_count}\t{h.ps_count}\t{h.gs_count}\t{h.digest16}\n"
                )
        print(f"[Orange Native Scanner] Manifest written to {args.out}")

    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
