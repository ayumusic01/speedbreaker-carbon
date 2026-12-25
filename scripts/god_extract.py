#!/usr/bin/env python3
"""Read an Xbox 360 Games on Demand (GOD / SVOD) package and convert it.

    python3 scripts/god_extract.py <header or folder>                    # info only
    python3 scripts/god_extract.py <header or folder> --xex default.xex  # extract default.xex
    python3 scripts/god_extract.py <header or folder> --extract out_dir  # extract every game file
    python3 scripts/god_extract.py <header or folder> --iso game.iso     # rebuild a raw XISO/GDF image

A GOD package is a small LIVE header file (for example D7216ACD838DD7E229C0)
plus a folder of the same name with .data appended (.../D7216ACD838DD7E229C0.data/Data0000, ...).
The parts hold 0x1000-byte blocks of the disc's GDF image, with SHA-1 hash
blocks interleaved every 204 data blocks. This script maps those blocks back
into the plain GDF filesystem, so no 5.5 GB temporary image is needed to
extract files or default.xex.

Note for SpeedBreaker: SpeedBreaker's static recompilation is tied to one exact
default.xex (USA Collector's Edition, SHA-256
922c7a1a2fc77405c43aac5159ad67fb0414c872084abc3335c68dbb4bec1815). Converting
another edition's GOD into an .iso or a default.xex does not make its executable
compatible with that build; Xenia can boot GOD packages and extracted folders
directly.
"""
import argparse
import hashlib
import os
import pathlib
import re
import struct
import sys

BLOCK = 0x1000
SECTOR = 0x800
HASHES_PER_BLOCK = BLOCK // 20   # 204 SHA-1 hashes per 0x1000-byte hash block
TOP_HASHES = (BLOCK - 36) // 20  # 203 top-level hashes per Data#### part
DATA_BLOCK_CAPACITY = TOP_HASHES * HASHES_PER_BLOCK  # 41412 data blocks per part


def be24(buf, off):
    return int.from_bytes(buf[off:off + 3], 'big')


class GodPackage:
    def __init__(self, path):
        path = pathlib.Path(path)
        if path.is_dir():
            headers = [p for p in path.iterdir()
                       if p.is_file() and re.fullmatch(r'[0-9A-Fa-f]{16,40}', p.name)
                       and (path / (p.name + '.data')).is_dir()]
            if len(headers) != 1:
                raise ValueError(f'expected one LIVE header beside a .data folder in {path}, found {len(headers)}')
            path = headers[0]
        self.header_path = path
        self.data_dir = pathlib.Path(str(path) + '.data')
        h = self.header = path.read_bytes()
        if h[:4] != b'LIVE' or len(h) < 0x3AA:
            raise ValueError(f'{path} is not a LIVE GOD header')
        self.title_id = struct.unpack_from('>I', h, 0x360)[0]
        self.media_id = struct.unpack_from('>I', h, 0x354)[0]
        self.display_name = h[0x411:0xD11].decode('utf-16-be', errors='replace').split('\x00')[0]
        self.root_hash = h[0x37D:0x391].hex()
        self.features = h[0x391]
        self.num_data_blocks = be24(h, 0x392)
        self.start_data_block = be24(h, 0x395)
        self.data_file_count = struct.unpack_from('>I', h, 0x39D)[0]
        self.data_file_combined_size = struct.unpack_from('>Q', h, 0x3A1)[0]
        if h[0x379] != 0x24 or struct.unpack_from('>I', h, 0x3A9)[0] != 1:
            raise ValueError(f'{path} is not an SVOD (Games on Demand) device descriptor')
        if self.features & 0x40:
            raise ValueError('enhanced GDF GOD packages are not supported')
        self.image_size = (self.start_data_block + self.num_data_blocks) * BLOCK
        self.files = [self.data_dir / f'Data{i:04d}' for i in range(self.data_file_count)]
        self._fds = {}

    def _fd(self, index):
        if index not in self._fds:
            p = self.files[index]
            if not p.is_file():
                raise ValueError(f'missing data part {p}')
            self._fds[index] = open(p, 'rb')
        return self._fds[index]

    def located(self, image_offset):
        """Map a GDF image byte offset to (part index, physical offset, max contiguous bytes)."""
        if image_offset < self.start_data_block * BLOCK or image_offset >= self.image_size:
            raise ValueError(f'GDF offset {image_offset:#x} outside the image data')
        db = image_offset // BLOCK - self.start_data_block
        part, in_part = divmod(db, DATA_BLOCK_CAPACITY)
        pos = (in_part + 2 + in_part // HASHES_PER_BLOCK) * BLOCK + image_offset % BLOCK
        group_end = (db // HASHES_PER_BLOCK + 1) * HASHES_PER_BLOCK * BLOCK + self.start_data_block * BLOCK
        return part, pos, group_end - image_offset

    def read(self, image_offset, size):
        """Read `size` bytes of the logical GDF image."""
        out = bytearray()
        while len(out) < size:
            at = image_offset + len(out)
            part, pos, n = self.located(at)
            n = min(n, size - len(out))
            f = self._fd(part)
            f.seek(pos)
            chunk = f.read(n)
            if len(chunk) != n:
                raise ValueError(f'short read from {self.files[part]} at {pos:#x}')
            out += chunk
        return bytes(out)

    def stream_to(self, image_offset, size, sink, chunk=1 << 20):
        """Stream `size` bytes of the logical GDF image into a callable (bytes -> None)."""
        left = size
        at = image_offset
        digest = hashlib.sha256()
        while left:
            part, pos, n = self.located(at)
            n = min(n, left, chunk)
            f = self._fd(part)
            f.seek(pos)
            data = f.read(n)
            if len(data) != n:
                raise ValueError(f'short read from {self.files[part]} at {pos:#x}')
            sink(data)
            digest.update(data)
            at += n
            left -= n
        return digest.hexdigest()

    def walk(self):
        """Walk the GDF directory tree; returns [(relative path, size, image offset), ...]."""
        desc = self.read(32 * SECTOR, SECTOR)
        if desc[:20] != b'MICROSOFT*XBOX*MEDIA':
            raise ValueError('no Xbox 360 game filesystem (GDF) volume descriptor at sector 0x20')
        root_sector, root_size = struct.unpack_from('<II', desc, 20)
        files = []
        pending = [(root_sector * SECTOR, root_size, '')]
        visited_tables = set()
        while pending:
            at_table, table_size, prefix = pending.pop()
            if table_size > (1 << 20) or at_table + table_size > self.image_size:
                raise ValueError(f'invalid directory table at {at_table:#x} ({table_size} bytes)')
            if at_table in visited_tables:
                continue
            visited_tables.add(at_table)
            table = self.read(at_table, table_size)
            seen_nodes = set()
            children = [0]
            while children:
                node = children.pop()
                if node >= table_size - 16 or node in seen_nodes:
                    continue
                seen_nodes.add(node)
                left, right, sector, fsize, attr, nlen = struct.unpack_from('<HHIIBB', table, node)
                if left == 0xFFFF and right == 0xFFFF:
                    continue
                name = table[node + 14:node + 14 + nlen].split(b'\x00', 1)[0].decode('ascii', errors='replace')
                rel = prefix + name
                off = sector * SECTOR
                if attr & 0x10:  # directory
                    if fsize:
                        pending.append((off, fsize, rel + '/'))
                elif name.lower() not in ('.', '..'):
                    files.append((rel, fsize, off))
                if left != 0xFFFF and left:
                    children.append(left * 4)
                if right != 0xFFFF and right:
                    children.append(right * 4)
        return sorted(files, key=lambda e: e[0])

    def close(self):
        for f in self._fds.values():
            f.close()
        self._fds.clear()


def safe_name(rel):
    parts = [p for p in rel.replace('\\', '/').split('/') if p and p not in ('.', '..')]
    if not parts:
        raise ValueError(f'unsafe path: {rel!r}')
    return pathlib.Path(*parts)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('package', help='GOD LIVE header file, or the folder holding the header and .data folder')
    out = ap.add_mutually_exclusive_group()
    out.add_argument('--xex', metavar='FILE', help='extract only default.xex to FILE')
    out.add_argument('--extract', metavar='DIR', help='extract every game file into DIR')
    out.add_argument('--iso', metavar='FILE', help='rebuild the raw XISO/GDF image at FILE')
    args = ap.parse_args()

    god = GodPackage(args.package)
    try:
        entries = god.walk()
        xex = next((e for e in entries if e[0].lower() == 'default.xex'), None)
        print(f'Title ID: {god.title_id:08X}  Media ID: {god.media_id:08X}')
        print(f'Name: {god.display_name}')
        print(f'Image: {god.image_size} bytes ({god.num_data_blocks} blocks)  Data parts: {god.data_file_count}')
        print(f'Files: {len(entries)}')
        if xex:
            sha = god.stream_to(xex[2], xex[1], lambda _: None)
            print(f'default.xex: {xex[1]} bytes  SHA-256 {sha}')
        else:
            print('WARNING: no default.xex in this package', file=sys.stderr)

        if args.xex:
            if not xex:
                ap.error('package has no default.xex')
            target = pathlib.Path(args.xex)
            target.parent.mkdir(parents=True, exist_ok=True)
            with open(target, 'wb') as out_f:
                god.stream_to(xex[2], xex[1], out_f.write)
            print(f'Wrote {target}')
        elif args.extract:
            root = pathlib.Path(args.extract)
            root.mkdir(parents=True, exist_ok=True)
            for rel, size, off in entries:
                target = root / safe_name(rel)
                target.parent.mkdir(parents=True, exist_ok=True)
                with open(target, 'wb') as out_f:
                    god.stream_to(off, size, out_f.write)
                print(f'  {rel} ({size} bytes)')
            print(f'Extracted {len(entries)} files to {root}')
        elif args.iso:
            target = pathlib.Path(args.iso)
            target.parent.mkdir(parents=True, exist_ok=True)
            with open(target, 'wb') as out_f:
                god.stream_to(0, god.image_size, out_f.write)
            print(f'Wrote {target} ({god.image_size} bytes)')
    finally:
        god.close()


if __name__ == '__main__':
    main()
