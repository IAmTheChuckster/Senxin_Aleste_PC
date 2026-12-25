"""Small PE helper for studying the game exe (stdlib only).

  python src/tools/pe.py strings <regex>     ASCII and UTF-16 strings matching regex
  python src/tools/pe.py calls <import>...   call sites of imported functions
"""
import re
import struct
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
EXE = REPO / "roms" / "Senxin Aleste" / "senxin_aleste_apm3.exe"


class PE:
    def __init__(self, path):
        self.data = Path(path).read_bytes()
        d = self.data
        nt = struct.unpack_from("<I", d, 0x3C)[0]
        nsec, optsize = struct.unpack_from("<H12xH", d, nt + 6)
        opt = nt + 24
        self.base = struct.unpack_from("<I", d, opt + 28)[0]
        self.sections = []
        for i in range(nsec):
            o = opt + optsize + i * 40
            name = d[o:o + 8].rstrip(b"\0").decode()
            vsize, rva, rsize, raw = struct.unpack_from("<IIII", d, o + 8)
            self.sections.append((name, rva, vsize, raw, rsize))
        self.imports = {}  # IAT address -> name
        rva = struct.unpack_from("<I", d, opt + 96 + 8)[0]
        o = self.off(rva)
        while True:
            oft, _, _, name_rva, ft = struct.unpack_from("<IIIII", d, o)
            if not name_rva:
                break
            dll = self.cstr(self.off(name_rva))
            t = self.off(oft or ft)
            i = 0
            while True:
                v = struct.unpack_from("<I", d, t + i * 4)[0]
                if not v:
                    break
                fn = f"#{v & 0xFFFF}" if v & 0x80000000 else self.cstr(self.off(v) + 2)
                self.imports[self.base + ft + i * 4] = f"{dll}!{fn}"
                i += 1
            o += 20

    def off(self, rva):
        for _, srva, vsize, raw, rsize in self.sections:
            if srva <= rva < srva + max(vsize, rsize):
                return raw + rva - srva
        raise ValueError(hex(rva))

    def va(self, off):
        for _, srva, _, raw, rsize in self.sections:
            if raw <= off < raw + rsize:
                return self.base + srva + off - raw
        return None

    def cstr(self, off):
        return self.data[off:self.data.index(b"\0", off)].decode("latin1")


def strings(pe, pattern):
    rx = re.compile(pattern, re.I)
    for m in re.finditer(rb"[\x20-\x7e]{3,}", pe.data):
        s = m.group().decode()
        if rx.search(s):
            print(f"{pe.va(m.start()) or 0:08x} A {s}")
    for m in re.finditer(rb"(?:[\x20-\x7e]\0){3,}", pe.data):
        s = m.group().decode("utf-16le")
        if rx.search(s):
            print(f"{pe.va(m.start()) or 0:08x} W {s}")


def disasm():
    """Disassembly lines of .text, cached under work/."""
    cache = REPO / "work" / "exe.asm"
    if not cache.exists():
        cache.parent.mkdir(exist_ok=True)
        with cache.open("w") as f:
            subprocess.run(["llvm-objdump", "-d", "--x86-asm-syntax=intel",
                            "--no-show-raw-insn", str(EXE)], stdout=f, check=True)
    return cache.read_text().splitlines()


def calls(pe, names, before=8, after=6):
    lines = disasm()
    for addr, name in pe.imports.items():
        if not any(n.lower() in name.lower() for n in names):
            continue
        # direct "call [iat]", jmp thunks and "mov reg, [iat]" all mention the slot
        slot = f"[0x{addr:x}]"
        hits = [i for i, l in enumerate(lines) if slot in l]
        print(f"=== {name} ({len(hits)} refs)")
        for i in hits[:6]:
            if "\tjmp\t" in lines[i]:
                thunk = lines[i].split(":")[0].strip()
                sites = [j for j, l in enumerate(lines) if f"call\t0x{thunk} " in l + " "]
                print(f"  thunk {thunk}, {len(sites)} callers")
            else:
                sites = [i]
            for j in sites[:4]:
                print("\n".join(lines[max(0, j - before):j + after]))
                print("  --")


def dis(start, end):
    for line in disasm():
        head = line.split(":")[0].strip()
        try:
            a = int(head, 16)
        except ValueError:
            continue
        if start <= a < end:
            print(line)


if __name__ == "__main__":
    pe = PE(EXE)
    cmd, args = sys.argv[1], sys.argv[2:]
    if cmd == "strings":
        strings(pe, args[0])
    elif cmd == "dis":
        dis(int(args[0], 16), int(args[1], 16))
    else:
        calls(pe, args)
