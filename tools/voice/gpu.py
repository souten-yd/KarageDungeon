"""GPU の空き待ち（ChaosHead の wait_free の流儀）。他のジョブ・モデルは止めず、空くまで待つ。"""
import json, subprocess, time, os

MIN_FREE_GIB = float(os.environ.get("MIN_FREE_GIB", "4"))


def vram_free_gib():
    try:
        out = subprocess.run(["rocm-smi", "--showmeminfo", "vram", "--json"], capture_output=True, text=True, timeout=30).stdout
        d = json.loads(out)["card0"]
        return (int(d["VRAM Total Memory (B)"]) - int(d["VRAM Total Used Memory (B)"])) / 2**30
    except Exception:
        return 99.0


def wait_free():
    t0 = time.time()
    while vram_free_gib() < MIN_FREE_GIB:
        if int(time.time() - t0) % 600 < 16:
            print("waiting for VRAM", round(vram_free_gib(), 1), flush=True)
        time.sleep(15)
