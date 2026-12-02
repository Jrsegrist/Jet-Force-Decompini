"""Read the matching build's MIPS ELF files (32-bit, big-endian): sections,
symbols and words by address.  Shared by the port's tools (stage1.py,
rl_calls.py)."""
import struct


class Elf:
    def __init__(self, path):
        d = open(path, "rb").read()
        if d[:4] != b"\x7fELF" or d[4] != 1 or d[5] != 2:
            raise ValueError("%s: not a 32-bit big-endian ELF" % path)
        self.data = d
        e_shoff, = struct.unpack_from(">I", d, 0x20)
        e_shentsize, e_shnum, e_shstrndx = struct.unpack_from(">HHH", d, 0x2E)
        sh = [struct.unpack_from(">10I", d, e_shoff + i * e_shentsize) for i in range(e_shnum)]
        shstr = sh[e_shstrndx]

        def cstr(off):
            return d[off:d.index(b"\0", off)].decode("latin-1")

        self.sections = []
        for s in sh:
            self.sections.append({"name": cstr(shstr[4] + s[0]), "type": s[1], "flags": s[2], "addr": s[3],
                                  "offset": s[4], "size": s[5]})
        self.symbols = []
        for s in sh:
            if s[1] != 2:   # SHT_SYMTAB
                continue
            strtab = sh[s[6]]
            for k in range(s[5] // 16):
                st_name, st_value, st_size, st_info, st_other, st_shndx = struct.unpack_from(
                    ">IIIBBH", d, s[4] + k * 16)
                if st_name == 0:
                    continue
                self.symbols.append({"name": cstr(strtab[4] + st_name), "value": st_value, "size": st_size,
                                     "type": st_info & 15, "bind": st_info >> 4, "shndx": st_shndx})

    def section_of(self, sym):
        n = sym["shndx"]
        if n == 0 or n >= 0xFF00:
            return None
        return self.sections[n]

    def word(self, addr):
        """The big-endian word at ADDR in an allocated section with contents, or None."""
        for s in self.sections:
            if s["type"] == 1 and (s["flags"] & 2) and s["addr"] <= addr < s["addr"] + s["size"]:
                return struct.unpack_from(">I", self.data, s["offset"] + addr - s["addr"])[0]
        return None


def is_exec(sec):
    return sec is not None and (sec["flags"] & 4) != 0
