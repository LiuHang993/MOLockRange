"""Rebuild and test the target-lock range, fighter and engineer-repair extensions for this MO installation."""
import argparse
import hashlib
import os
import re
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = next(p for p in HERE.parents if (p/"gamemd.exe").is_file())
ARCHIVE = ROOT / "backups/phobos-05-20261219"
sys.path.insert(0, str(ROOT / ".pylibs"))
import pefile
from capstone import Cs, CS_ARCH_X86, CS_MODE_32, CS_GRP_BRANCH_RELATIVE

SDK_LIB = Path(os.environ.get("ProgramFiles(x86)", "C:/Program Files (x86)")) / "Windows Kits/10/Lib"
EXPECTED = {
    "gamemd.exe": "7cd005d263fde203d9c84548200a057a8df61d724da3c6bd1e521eeb61cd0747",
}
PHOBOS = {
    "legacy": "517aea49a65508cc5bd5230e4d7006d5ba28280046e49892e84e3e26545a3f4f",
    "alpha2": "923d0f72e0149ee4196c0a79612a90877039e9bd6e2e716b6f29570ff270a5c7",
}
SITES = {0x6f72e3: "8b83a0000000", 0x419808: "8d4c24708bf8",
         0x4d56e6: "81ff00020000",
         0x418131: "8b86b4020000", 0x418bae: "0500040000"}

SITES.update({
    0x413f68: "8bc65f5e5d5b",  # JetCreated
    0x41b591: "8d8ec4060000",  # JetLoaded
    0x414bb9: "8b86ac000000",  # JetTick
    0x6fb061: "ff9224010000",  # JetReload, after Ares/native timed reload store
    0x6f4cc8: "89befc020000",  # radio reload: before the hardcoded ammo store
    0x70a368: "8b98e4030000",  # PipScale=Ammo, immediately before Phobos
    0x5b3176: "ff9210020000",  # JetAttack
    0x5b31dc: "ff9220020000",  # JetPatrol
    0x6f3356: "8a88d50c0000",  # JetSelect, numbered weapons
    0x6f338b: "8b166a018bce",  # JetSelect, primary/secondary
    0x41a9ed: "8b4c241450",  # JetCanFire
    0x6f8f29: "f6c701897c2414",  # JetPatrolThreats
    0x6f7d90: "8a8681000000",  # JetPatrolCandidate
    0x6f85c8: "837c244c06",  # JetPatrolBuildings, before Phobos threat filter
    0x41b648: "0fbe86d3060000",  # JetChecksum
    0x4186e2: "8b1189542448",  # after Ares/Phobos follow-up volley hooks
    0x6fd366: "8b4c244c85c9",  # LaserZap, resolved world source, before target coordinates
    0x6385c0: "81ece0000000",  # planning manager, before it enqueues the next order
    0x6f9e55: "568bf133ed",  # EngineerRepairTick: after Phobos' 0x6F9E50 TechnoClass_AI hook
})

def check_overlap(filename, address, size):
    for site, expected in SITES.items():
        if max(address, site) < min(address + size, site + len(expected) // 2):
            raise SystemExit(f"Hook conflict in {filename} at {site:#x}")


def check_inputs(builds):
    for mode,path in builds.items():
        if hashlib.sha256(path.read_bytes()).hexdigest() != PHOBOS[mode]:
            raise SystemExit("Wrong Phobos fixture: " + mode)
    if hashlib.sha256((ROOT/"Phobos.dll").read_bytes()).hexdigest() not in PHOBOS.values():
        raise SystemExit("Unsupported active Phobos.dll")
    for filename, digest in EXPECTED.items():
        if hashlib.sha256((ROOT / filename).read_bytes()).hexdigest() != digest:
            raise SystemExit(f"{filename} differs from the supported build. Review the ABI before building.")
    game = pefile.PE(str(ROOT / "gamemd.exe"), fast_load=True)
    decoder = Cs(CS_ARCH_X86, CS_MODE_32)
    decoder.detail = True
    for address, expected in SITES.items():
        original = game.get_data(address - game.OPTIONAL_HEADER.ImageBase, len(expected) // 2)
        assert original.hex() == expected, hex(address)
        # This Syringe build copies displaced bytes verbatim when a callback returns zero.
        instructions = list(decoder.disasm(original, address))
        if sum(i.size for i in instructions) != len(original):
            raise SystemExit(f"Incomplete instruction at hook {address:#x}")
        for instruction in instructions:
            if instruction.group(CS_GRP_BRANCH_RELATIVE):
                raise SystemExit(f"Cannot replay relative {instruction.mnemonic} at {instruction.address:#x}")
    for path in set(ROOT.glob("*.dll")) | set(builds.values()):
        if path.name.lower() == "molockrange.dll":
            continue
        manifest = path.with_suffix(".dll.inj")
        if manifest.is_file():
            for line in manifest.read_text(encoding="latin1").splitlines():
                record = re.match(r"\s*([0-9a-fA-F]+)\s*=\s*\w+\s*,\s*(\d+)", line)
                if record:
                    check_overlap(manifest.name, int(record[1], 16), int(record[2]))
        pe = pefile.PE(str(path), fast_load=True)
        for sec in pe.sections:
            kind = sec.Name.rstrip(b"\0")
            if kind not in (b".syhks00", b".patch"):
                continue
            stride = 16 if kind == b".syhks00" else 12
            data = sec.get_data()[:sec.Misc_VirtualSize]
            offset = 0
            while offset + 8 <= len(data):
                address, size = struct.unpack_from("<II", data, offset)
                # CnCNet shim patches store their bytes inline, Phobos stores a pointer.
                inline = kind == b".patch" and path.name.lower() in {"cncnet5.dll", "cncnet5mo.dll"}
                offset += 8 + size if inline else stride
                check_overlap(path.name, address, size)

def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--bin", type=Path, help="MinGW-w64 bin directory with i386 PE support")
    cli.add_argument("--install", action="store_true", help="install the tested DLL in the game root")
    cli.add_argument("--legacy", type=Path, default=ARCHIVE/"B48/Phobos.dll")
    cli.add_argument("--alpha2", type=Path, default=ARCHIVE/"alpha2/Phobos.dll")
    cli.add_argument("--out", type=Path, help="stage DLL outside the game root")
    args = cli.parse_args()
    if args.out and (args.install or args.out.name.lower() != "molockrange.dll" or args.out.resolve().parent==ROOT):
        cli.error("--out requires a separate MOLockRange.dll outside the game root, without --install")
    builds={"legacy":args.legacy.resolve(),"alpha2":args.alpha2.resolve()}
    check_inputs(builds)
    compiler = shutil.which("g++")
    bin_dir = args.bin or (Path(compiler).parent if compiler else Path("D:/CLion 2024.1.4/bin/mingw/bin"))
    kernel = max(SDK_LIB.glob("*/um/x86/kernel32.Lib"), key=lambda p: tuple(map(int,p.parents[2].name.split("."))))
    env = dict(os.environ, PATH=str(bin_dir) + os.pathsep + os.environ["PATH"])
    def run(command):
        subprocess.run(command, check=True, env=env, cwd=ROOT)
    def compile_source(source, obj):
        run([bin_dir / "g++.exe", "-m32", "-std=c++17", "-Os", "-Wall", "-Wextra", "-Werror",
             "-fno-exceptions", "-fno-rtti", "-fno-builtin", "-fno-stack-protector",
             "-c", HERE / source, "-o", obj])
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        dll = work / "MOLockRange.dll"
        obj = work / "lock.o"
        compile_source("lock_range.cpp", obj)
        jet = work / "jet.o"
        compile_source("jet_combat.cpp", jet)
        link = [bin_dir / "ld.exe", "-mi386pe", "--no-insert-timestamp", "--disable-auto-import", "-s"]
        run([*link, "--dll", "--entry", "0", "--image-base", "0x67000000", "-o", dll, obj, jet, kernel])
        pe = pefile.PE(str(dll))
        assert pe.FILE_HEADER.Machine == 0x14c and pe.OPTIONAL_HEADER.AddressOfEntryPoint == 0
        exports = {s.name for s in pe.DIRECTORY_ENTRY_EXPORT.symbols}
        assert b"SyringeHandshake" in exports
        records = next(s for s in pe.sections if s.Name == b".syhks00")
        sites = {}
        for addr, count, textptr, _ in struct.iter_unpack("<4I", records.get_data()[:records.Misc_VirtualSize]):
            assert pe.get_string_at_rva(textptr - pe.OPTIONAL_HEADER.ImageBase) in exports
            sites[addr] = count
        assert sites == {a:len(b)//2 for a,b in SITES.items()}
        assert {x.dll.lower() for x in pe.DIRECTORY_ENTRY_IMPORT} == {b"kernel32.dll"}
        pe.close()
        runner = work / "range_test.exe"
        compile_source("range_test.cpp", obj)
        compile_source("jet_test.cpp", jet)
        # Model the host's INI reader and its global rules pointer in the test EXE.
        fixture = work / "ini-fixture.ld"
        fixture.write_text("""SECTIONS {
            .pipdraw ALIGN(0x1000) : { . = ABSOLUTE(0x4aed70); KEEP(*(.mockdraw)) }
            .iniapi ALIGN(0x1000) : { . = ABSOLUTE(0x5276d0); KEEP(*(.mockread))
                . = ABSOLUTE(0x528a10); KEEP(*(.mockstring))
                . = ABSOLUTE(0x5295f0); KEEP(*(.mockbool)) }
            .jetvtable ALIGN(0x1000) : { . = ABSOLUTE(0x7e22a4); KEEP(*(.mockjets)) }
            .palette ALIGN(0x1000) : { . = ABSOLUTE(0x87f6c4); LONG(0x1111); }
            .inirules ALIGN(0x1000) : { . = ABSOLUTE(0x887048); KEEP(*(.mockcfg))
                . = ABSOLUTE(0x887314); LONG(0x2222);
                . = ABSOLUTE(0x887568); KEEP(*(.mockweapons)) }
            .testframe ALIGN(0x1000) : { . = ABSOLUTE(0xa8ed84); _jetScenarioFrame = .; LONG(1);
                . = ABSOLUTE(0xac1480); LONG(0x3333); }
        } INSERT BEFORE .reloc;""", encoding="ascii")
        run([*link, "--subsystem", "console", "--entry", "_testMain", "-T", fixture,
             "--disable-dynamicbase", "--image-base", "0x400000", "-o", runner, obj, jet, kernel])
        for mode in ("legacy", "alpha2", "unknown"):
            blob = bytearray(builds.get(mode, builds["alpha2"]).read_bytes())
            if mode == "unknown":
                # Same timestamp and image size, wrong CodeView GUID in a temporary copy.
                ix = blob.index(bytes.fromhex("52534453b0388dab32826a4a9abc49167e10a597"))
                blob[ix+4] ^= 1
            (work/"Phobos.dll").write_bytes(blob)
            subprocess.run([runner], check=True, cwd=work, env=dict(env, MO_RANGE_TEST=mode))
            print("PASS combined 32-bit callbacks:", mode)
        if args.out:
            shutil.copyfile(dll,args.out)
        print("combined SHA-256",hashlib.sha256(dll.read_bytes()).hexdigest())
        if args.install:
            destination = ROOT / "MOLockRange.dll"
            with tempfile.NamedTemporaryFile(dir=ROOT, delete=False) as pending:
                pending.write(dll.read_bytes())
            try:
                os.replace(pending.name, destination)
            finally:
                Path(pending.name).unlink(missing_ok=True)
        print("PASS: executable and Phobos fingerprints, hook boundaries, exports, 32-bit range, fighter mission and engineer repair tests"
              + ("; installed MOLockRange.dll" if args.install else ""))

if __name__ == "__main__":
    main()
