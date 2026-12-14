"""List the native commands of SOCOM FTB's UI scripts (UCUS-98615 v1.01).

The front end's UI scripts call native commands through the table at
0x08C315DC: 24-byte entries, function pointer at +12, key of the command name
at +20. The keys are hashed from the names at start up by code that loads
each name into $a1 (lui/addiu), calls the hash routine and stores the result
at table + 24 * index + 20 through $s1; this script reads that code with
dump_function and prints index, name and function address. Nothing is
written; the output contains names and addresses only.

Usage:
  python list_ui_commands.py <dump_function.exe> <BOOT.BIN> [start_hex] [count_hex]
Defaults: start 0891F000, count 2000 (instructions), which covers the builder.
"""
import re
import struct
import subprocess
import sys

TABLE = 0x08C315DC
ENTRY_SIZE = 24
LOAD_BASE = 0x08804000
LINE = re.compile(r"^0x([0-9A-F]+) 0x[0-9A-F]+ (\w+) rs=(\d+) rt=(\d+) rd=\d+ sa=\d+ imm=(-?\d+)")


def load_segments(data):
    phoff = struct.unpack_from("<I", data, 0x1C)[0]
    phnum = struct.unpack_from("<H", data, 0x2C)[0]
    segments = []
    for index in range(phnum):
        p_type, p_offset, p_vaddr, _, p_filesz, _, _, _ = struct.unpack_from("<8I", data, phoff + 32 * index)
        if p_type == 1:
            segments.append((p_offset, LOAD_BASE + p_vaddr, p_filesz))
    return segments


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        return 2
    dump_exe, boot = sys.argv[1], sys.argv[2]
    start = sys.argv[3] if len(sys.argv) > 3 else "0891F000"
    count = sys.argv[4] if len(sys.argv) > 4 else "2000"
    data = open(boot, "rb").read()
    segments = load_segments(data)

    def file_offset(address):
        for offset, vaddr, size in segments:
            if vaddr <= address < vaddr + size:
                return offset + address - vaddr
        return None

    def c_string(address):
        offset = file_offset(address)
        if offset is None:
            return "?"
        return data[offset:data.index(b"\0", offset)].decode("latin-1")

    def function_of(index):
        offset = file_offset(TABLE + ENTRY_SIZE * index + 12)
        if offset is None:
            return None
        pointer = struct.unpack_from("<I", data, offset)[0]
        return pointer + LOAD_BASE  # relocated at load like the rest of the image

    listing = subprocess.run([dump_exe, boot, start, count], capture_output=True, text=True, check=True).stdout
    upper = {}
    name = None
    for line in listing.splitlines():
        match = LINE.match(line)
        if not match:
            continue
        _, op, rs, rt, imm = match.groups()
        rs, rt, imm = int(rs), int(rt), int(imm)
        if op == "lui":
            upper[rt] = (imm & 0xFFFF) << 16
        elif op == "addiu" and rs == rt == 5 and 5 in upper:
            name = (upper[5] + imm) & 0xFFFFFFFF
        elif op == "sw" and rs == 17 and rt == 4 and name is not None and (imm - 20) % ENTRY_SIZE == 0:
            index = (imm - 20) // ENTRY_SIZE
            function = function_of(index)
            print(f"{index:4d} {c_string(name):36s} {function:08X}" if function else f"{index:4d} {c_string(name)}")
            name = None
    return 0


if __name__ == "__main__":
    sys.exit(main())
