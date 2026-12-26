"""Build a private, reproducible PCRecomp reference from the Windows retail executable."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys

TOOLKIT = "d0e6a59009a848c38bd60d86f5de25010b472ce4"
RETAIL = "82bf1e31ad6c811a4915f49da1a5ea841cc23b37b0ee212c6d90fddbba97d011"


def sha256(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def check_location(directory):
    for parent in [directory, *directory.parents]:
        if (parent / ".git").exists():
            raise SystemExit(f"Choose an output directory outside Git ({parent}).")


def check_inputs(image, toolkit):
    if sha256(image) != RETAIL:
        raise SystemExit("This profile needs the September 1996 US NHC.EXE. Unknown image.")
    pin = subprocess.check_output(
        ["git", "-C", str(toolkit), "rev-parse", "HEAD"], text=True, timeout=15
    ).strip()
    if pin != TOOLKIT:
        raise SystemExit(f"Use sp00nznet/pcrecomp at {TOOLKIT}.")


def write_abi(out, addresses):
    # Generate declarations and one ordered dispatch table for this single image.
    with (out / "recomp_funcs.h").open("x", encoding="ascii", newline="\n") as f:
        f.write("#pragma once\n#include <stdint.h>\n")
        for addr in addresses:
            f.write(f"void sub_{addr:08X}(void);\n")
    with (out / "recomp_dispatch.c").open("x", encoding="ascii", newline="\n") as f:
        f.write('#include "recomp_types.h"\n#include "recomp_funcs.h"\n')
        f.write("const recomp_dispatch_entry_t recomp_dispatch_table[] = {\n")
        for addr in addresses:
            f.write(f"    {{0x{addr:08X}u, sub_{addr:08X}}},\n")
        f.write("};\n")
        f.write(f"const uint32_t recomp_dispatch_count = {len(addresses)}u;\n")


def build(image, toolkit, out, resume=False):
    check_location(out)
    check_inputs(image, toolkit)
    out.mkdir(exist_ok=True, parents=True)
    generated = out / "lift"
    if generated.exists() or generated.is_symlink() or getattr(generated, "is_junction", lambda: False)():
        raise SystemExit("Refusing to overwrite a prior lift. Choose an unused directory.")
    pe, catalog = out / "pe.json", out / "functions.json"
    tools = toolkit / "tools"
    if not resume:
        if pe.exists() or catalog.exists():
            raise SystemExit("Choose a fresh directory for the baseline.")
        for script, args in [
            ("pe/pe_analyze.py", ["--json", pe, "--hash"]),
            ("disasm/disasm32.py", ["--output", catalog, "--pe-json", pe]),
        ]:
            subprocess.run([sys.executable, "-B", tools / script, image, *args],
                           cwd=out, check=True, timeout=600)
    metadata = json.loads(pe.read_text(encoding="utf-8"))
    disasm = json.loads(catalog.read_text(encoding="utf-8"))
    if (metadata.get("sha1") != "668c907684c55f330861010790a0ef731d7fd44a"
            or metadata.get("filename", "").upper() != "NHC.EXE"):
        raise SystemExit("PE report does not match the retail build")
    if disasm["exe"].upper() != "NHC.EXE" or disasm["image_base"] != 0x400000:
        raise SystemExit("Unexpected PCRecomp catalog.")
    sys.path[:0] = [str(tools / t) for t in ("lift", "pe", "disasm")]
    from drive32 import lift_image
    stats, addrs = lift_image(str(image), str(catalog), str(generated), split=200)
    write_abi(generated, sorted(set(addrs)))
    record = {"image_sha256": RETAIL, "pcrecomp": TOOLKIT, "disassembly": disasm["stats"],
              "dispatch_entries": len(addrs), "lift": stats}
    (out / "baseline.json").write_text(json.dumps(record, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(record, indent=2))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path)
    parser.add_argument("pcrecomp", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--resume-catalog", action="store_true",
                        help="Import your own existing PE report and catalog from this profile")
    args = parser.parse_args()
    build(args.image.resolve(), args.pcrecomp.resolve(), args.output.resolve(), args.resume_catalog)
