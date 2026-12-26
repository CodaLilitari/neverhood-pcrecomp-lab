"""Record original return values for small, isolated US executable routines."""
import argparse
from pathlib import Path
import random
import struct
import unicorn as uc
from unicorn import x86_const as x
from baseline import RETAIL, sha256, check_location

TEXT = 0x401000
DATA = 0x600000
STACK = 0x700000
END = 0x800000
TABLE = DATA + 0x1000
LOOKUP = 0x493A60
SET_RATE = 0x451160
GET_RATE = 0x451180


def case_tables(keys):
    """The game sorts a prefix and linearly scans recent additions."""
    rng = random.Random(1996)
    for n in (0, 1, 2, 10, 11, 12, 13, 31, 64):
        table = sorted(rng.sample(range(1, 2**32 - 1), n))
        for prefix in sorted({0, n // 2, n}):
            tail = table[prefix:]
            rng.shuffle(tail)
            yield table[:prefix] + tail, prefix
    if keys:
        yield keys, len(keys)
        more = keys[-17:]
        rng.shuffle(more)
        yield keys[:-17] + more, len(keys) - 17


def read_keys(folder):
    keys = set()
    for name in ("A", "C", "HD", "I", "M", "S", "T"):
        with (folder / (name + ".BLB")).open("rb") as f:
            magic, version, _, _, n = struct.unpack("<IHHII", f.read(16))
            if (magic, version) != (0x02004940, 7) or n > 65535:
                raise ValueError("Expected original Neverhood BLB index")
            keys.update(struct.unpack(f"<{n}I", f.read(n * 4)))
    if len(keys) > 65535:
        raise ValueError("Retail index count must fit in 16 bits")
    return sorted(keys)


def record(image, keys, out):
    if sha256(image) != RETAIL:
        raise ValueError("Unexpected executable")
    check_location(out.resolve())
    cpu = uc.Uc(uc.UC_ARCH_X86, uc.UC_MODE_32)
    cpu.mem_map(TEXT, 0x9D000)
    cpu.mem_write(TEXT, image.read_bytes()[0x400:0x9C800])
    cpu.mem_protect(TEXT, 0x9D000, uc.UC_PROT_READ | uc.UC_PROT_EXEC)
    cpu.mem_map(DATA, 0x100000, uc.UC_PROT_READ | uc.UC_PROT_WRITE)
    cpu.mem_map(STACK, 0x3000, uc.UC_PROT_READ | uc.UC_PROT_WRITE)
    cpu.mem_map(END, 0x1000, uc.UC_PROT_EXEC)

    def invoke(address, *args):
        sp = STACK + 0x2000
        cpu.reg_write(x.UC_X86_REG_ESP, sp)
        cpu.reg_write(x.UC_X86_REG_ECX, DATA)
        cpu.mem_write(sp, struct.pack("<I" + "I" * len(args), END, *args))
        cpu.emu_start(address, END, count=100000)
        if cpu.reg_read(x.UC_X86_REG_EIP) != END:
            raise ValueError("Did not return within the instruction budget")
        if cpu.reg_read(x.UC_X86_REG_ESP) != sp + 4 * (len(args) + 1):
            raise ValueError("Unexpected stack cleanup")
        return cpu.reg_read(x.UC_X86_REG_EAX)

    queries = 0
    with out.open("x", encoding="ascii", newline="\n") as f:
        for table, prefix in case_tables(keys):
            cpu.mem_write(DATA, struct.pack("<I14xHH", TABLE, len(table), prefix))
            records = b"".join(struct.pack("<I8x", key) for key in table)
            if records:
                cpu.mem_write(TABLE, records)
            print("table", len(table), prefix, *table, file=f)
            positions = {v: i for i, v in enumerate(table)}
            checks = [*table, 0, 0xFFFFFFFF, 0x7FFFFFFF, 0x80000000]
            checks.extend((v - 1) & 0xFFFFFFFF for v in table[::11])
            for key in checks:
                result = invoke(LOOKUP, key)
                index = (result - TABLE) // 12 if result else -1
                if index != positions.get(key, -1) or (result and result != TABLE + 12 * index):
                    raise ValueError(f"Lookup discrepancy for {key:08x}")
                print("lookup", key, index, file=f)
                queries += 1
        for rate in range(1, 1001):
            invoke(SET_RATE, rate)
            period, = struct.unpack("<I", cpu.mem_read(DATA + 32, 4))
            observed = invoke(GET_RATE)
            print("rate", rate, period, observed, file=f)
    print(f"Recorded {queries} searches and 1000 clock round trips with {len(keys)} retail IDs.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--banks", type=Path, help="Also test the original resource IDs")
    args = parser.parse_args()
    record(args.image, read_keys(args.banks) if args.banks else [], args.output)
