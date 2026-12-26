#!/usr/bin/env python3
"""Makes expansion.pak on the player's own computer: downloads hg-engine from
its GitHub page (always the same version), runs build_pack.py and checks that
the file is the one everybody has. Started by get-expansion.bat / .sh, which
bring Python's part: pip install -r requirements.txt.

Usage: get_pack.py OUT.pak WORK_DIR
"""
import hashlib
import os
import pathlib
import subprocess
import sys
import urllib.request
import zipfile

HERE = pathlib.Path(__file__).resolve().parent
COMMIT = "7ddbf007e2aac272b1e7abbd54c023acc4affe6f"
URL = f"https://github.com/BluRosie/hg-engine/archive/{COMMIT}.zip"
SHA256 = "1359a4407489ec4f36554645b0f4826ef9b605ca002a5fa382a9f299f7f70c99"   # of the finished pack: update it with the builder


def download(url, path):
    with urllib.request.urlopen(url) as r, open(path, "wb") as f:
        done = 0
        while block := r.read(1 << 20):
            f.write(block)
            done += len(block)
            print(f"\r  {done >> 20} MB", end="", flush=True)
    print()


def extract(archive, folder):
    root = folder.resolve()
    with zipfile.ZipFile(archive) as z:
        for info in z.infolist():
            path = (root / info.filename.partition("/")[2]).resolve()   # without the folder of the archive
            if info.is_dir() or root not in path.parents:
                continue
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(z.read(info))


def main():
    out, work = pathlib.Path(sys.argv[1]).resolve(), pathlib.Path(sys.argv[2]).resolve()
    import ziglang   # a clang that needs no installation
    zig = pathlib.Path(ziglang.__file__).parent / ("zig.exe" if os.name == "nt" else "zig")
    work.mkdir(parents=True, exist_ok=True)
    print("Downloading hg-engine (by BluRosie and its contributors)...", flush=True)
    download(URL, work / "hg-engine.zip")
    extract(work / "hg-engine.zip", work / "hge")
    print("Building the pack. This takes a few minutes...", flush=True)
    made = work / "expansion.pak"
    r = subprocess.run([sys.executable, str(HERE / "build_pack.py"), str(work / "hge"), str(made), "--cc", str(zig)],
                       env={**os.environ, "PYTHONUTF8": "1", "ZIG_GLOBAL_CACHE_DIR": str(work / "zig"), "ZIG_LOCAL_CACHE_DIR": str(work / "zig")},
                       stdout=subprocess.DEVNULL)
    if r.returncode or not made.exists():
        sys.exit("The pack could not be built.")
    digest = hashlib.sha256(made.read_bytes()).hexdigest()
    if digest != SHA256:
        sys.exit(f"The pack is not the one the other players have ({digest}). Nothing was installed.")
    temporary = out.with_suffix(".tmp")
    temporary.write_bytes(made.read_bytes())
    os.replace(temporary, out)
    credits = (work / "hge" / "CREDITS.md").read_bytes()
    out.with_name("expansion-credits.txt").write_bytes(b"Made from hg-engine, https://github.com/BluRosie/hg-engine. Never for money.\n\n" + credits)
    print(f"Done: {out}")


if __name__ == "__main__":
    main()
