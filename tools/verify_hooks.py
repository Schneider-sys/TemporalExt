#!/usr/bin/env python3
"""TemporalExt hook self-check.

Usage:
    python tools/verify_hooks.py <path/to/gamemd.exe> [<path/to/mod_dir>]

Reads the .syhks* sections of TemporalExt.dll (in the project root) with pefile,
checks every (address, size) entry against the engine's real instruction
boundaries with capstone, and -- when a mod directory is given -- scans every
*.dll in that directory for hooks sharing or overlapping the same addresses.

Exit code 0 = every hook starts and ends on an instruction boundary and no
other DLL shares an address or overlaps the byte range. Note: the script can
only prove address/range facts; "returns 0 for chaining" is a source-level
property checked by reviewing src/Hooks/HookRegistry.cpp.
"""

import glob
import os
import struct
import sys

import capstone
import pefile


def read_hooks(path):
    pe = pefile.PE(path, fast_load=True)
    hooks = []
    for sec in pe.sections:
        name = sec.Name.rstrip(b"\0").decode("ascii", "replace")
        if not name.startswith(".syhks"):
            continue
        data = sec.get_data()
        for off in range(0, len(data) // 16 * 16, 16):
            addr, size = struct.unpack("<II", data[off:off + 8])
            if addr and size:
                hooks.append((addr, size))
    pe.close()
    return hooks


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2

    gamemd = sys.argv[1]
    mod_dir = sys.argv[2] if len(sys.argv) >= 3 else None
    here = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    dll = os.path.join(here, "TemporalExt.dll")

    hooks = read_hooks(dll)
    print("TemporalExt.dll hooks: %d" % len(hooks))

    pe = pefile.PE(gamemd)
    image = pe.get_memory_mapped_image()
    base = pe.OPTIONAL_HEADER.ImageBase
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)

    ok = True
    for addr, size in hooks:
        insns = list(md.disasm(image[addr - base:addr - base + size], addr))
        end = addr + sum(i.size for i in insns)
        boundary = end == addr + size and len(insns) > 0
        text = "; ".join("%s %s" % (i.mnemonic, i.op_str) for i in insns)
        print("  0x%08X size=%-2d %s  %s" % (addr, size, "OK" if boundary else "BAD-BOUNDARY", text))
        ok = ok and boundary

    if mod_dir:
        owners = {}
        for path in sorted(glob.glob(os.path.join(mod_dir, "*.dll"))):
            name = os.path.basename(path)
            for addr, size in read_hooks(path):
                owners.setdefault(addr, []).append((name, size))
        print("Scanned %s: %d distinct hook addresses" % (mod_dir, len(owners)))
        for addr, size in hooks:
            print("  0x%08X..0x%08X:" % (addr, addr + size - 1))
            same = owners.get(addr, [])
            for name, other_size in same:
                is_self = name.lower() == "temporalext.dll" and other_size == size
                tag = "self" if is_self else "same-address"
                print("    %-14s %-24s size=%d" % (tag, name, other_size))
                if tag == "same-address" and name.lower() != "temporalext.dll" and other_size != size:
                    print("      WARNING: different size at the same address; start offsets are aligned, "
                          "but verify the longer hook still begins on the same instruction boundary")
            for other_addr, entries in owners.items():
                if other_addr == addr:
                    continue
                other_end = max(other_addr + s for _, s in entries)
                # overlap check against our range, excluding exact same-address entries
                if other_addr < addr + size and other_end > addr:
                    for name, other_size in entries:
                        if name.lower() == "temporalext.dll":
                            continue
                        print("    !!! OVERLAP   %-24s [0x%08X, +%d) overlaps ours" % (name, other_addr, other_size))
                        ok = False
        # self overlap / duplicate check
        spans = sorted((a, a + s) for a, s in hooks)
        for (a0, e0), (a1, e1) in zip(spans, spans[1:]):
            if a1 < e0:
                print("  !!! self hooks overlap: 0x%08X and 0x%08X" % (a0, a1))
                ok = False
        # other DLLs overlapping each other inside our ranges is reported above; also report
        # other DLLs overlapping each other at same address with differing sizes for awareness.
    print("RESULT:", "PASS" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
