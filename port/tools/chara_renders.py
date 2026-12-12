#!/usr/bin/env python3
"""Makes the character select's renders (renders/chara_<id>.png) from the game's own models, one run per character.

For each character the game runs its attract-demo battle with that fighter (BT3_DEMO + BT3_CHARA, facing the camera
with BT3_CHARA_SIDE=1), drawing only the fighters over magenta (BT4_CUTOUT=1). A screenshot is taken at --frame and
keyed into a transparent PNG with cutout_renders.py, the same way as the main menu's renders.

Run it from the folder of an installed game (where BT4decomp and gamedata/ are):

    python3 /path/to/port/tools/chara_renders.py --ids 0-160 --box 900,80,1800,1080
    python3 /path/to/port/tools/chara_renders.py --ids 12 --costumes 0-3      (renders/chara_12_<n>.png)

--box keeps the fighter that faces the camera when both are on screen (in the screenshot's pixels): make one
character first, look at the screenshot it keeps (--keep), and pick the box from it. Existing files are skipped
unless --force. Only the standard library.
"""
import argparse
import glob
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))


def numbers(text):
    out = []
    for part in text.split(","):
        if "-" in part:
            a, b = part.split("-", 1)
            out += range(int(a, 0), int(b, 0) + 1)
        elif part:
            out.append(int(part, 0))
    return out


def capture(exe, chara, costume, frame, timeout, shots):
    env = dict(os.environ, BT4_CUTOUT="1", BT3_DEMO="1", BT3_CHARA=str(chara), BT3_CHARA_SIDE="1",
               BT3_SHOT="30", BT3_SHOT_DIR=shots)
    if costume is not None:
        env["BT3_COSTUME"] = str(costume)
    for name in glob.glob(os.path.join(shots, "*.ppm")):
        os.remove(name)
    proc = subprocess.Popen([exe], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    found, start = None, time.time()
    try:
        while time.time() - start < timeout and proc.poll() is None:
            for name in sorted(glob.glob(os.path.join(shots, "gpu_*.ppm"))):
                m = re.match(r"gpu_(\d+)", os.path.basename(name))
                if m and int(m.group(1)) >= frame:
                    found = name
                    break
            if found:
                time.sleep(0.5)  # (the file may still be being written)
                break
            time.sleep(0.25)
    finally:
        if proc.poll() is None:
            proc.terminate()
            try:
                proc.wait(5)
            except subprocess.TimeoutExpired:
                proc.kill()
    return found


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--ids", required=True, help="character ids: 12 or 0-160 or 1,5,9")
    ap.add_argument("--costumes", help="costumes too (renders/chara_<id>_<n>.png): 0-3; default: one picture per character")
    ap.add_argument("--exe", default="./BT4decomp", help="the game program; default ./BT4decomp")
    ap.add_argument("--out", default="renders", help="where the pictures go; default renders/")
    ap.add_argument("--frame", type=int, default=600, help="frame of the screenshot; default 600")
    ap.add_argument("--box", help="x0,y0,x1,y1: the part of the screenshot with the fighter")
    ap.add_argument("--height", type=int, default=900, help="rows of each picture; default 900")
    ap.add_argument("--timeout", type=float, default=90, help="seconds per run; default 90")
    ap.add_argument("--keep", action="store_true", help="also keep each screenshot (<out>/shot_<id>.ppm)")
    ap.add_argument("--force", action="store_true", help="make pictures that already exist again")
    args = ap.parse_args()

    os.makedirs(args.out, exist_ok=True)
    shots = tempfile.mkdtemp(prefix="bt4-chara-shots-")
    costumes = numbers(args.costumes) if args.costumes else [None]
    made = failed = 0
    try:
        for chara in numbers(args.ids):
            for costume in costumes:
                name = f"chara_{chara}.png" if costume is None else f"chara_{chara}_{costume}.png"
                out = os.path.join(args.out, name)
                if os.path.exists(out) and not args.force:
                    continue
                shot = capture(args.exe, chara, costume, args.frame, args.timeout, shots)
                if shot is None:
                    print(f"{name}: no screenshot (the run ended or took longer than {args.timeout:.0f} s)")
                    failed += 1
                    continue
                if args.keep:
                    shutil.copy(shot, os.path.join(args.out, f"shot_{name[6:-4]}.ppm"))
                cmd = [sys.executable, os.path.join(HERE, "cutout_renders.py"), shot, out, "--height", str(args.height)]
                if args.box:
                    cmd += ["--box", args.box]
                r = subprocess.run(cmd, capture_output=True, text=True)
                if r.returncode != 0:
                    print(f"{name}: {r.stderr.strip() or r.stdout.strip()}")
                    failed += 1
                    continue
                print(name)
                made += 1
    finally:
        shutil.rmtree(shots, ignore_errors=True)
    print(f"{made} made, {failed} failed")
    return 1 if failed and not made else 0


if __name__ == "__main__":
    sys.exit(main())
