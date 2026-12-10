#!/usr/bin/env python3
"""全台詞を Irodori で読ませる（ChaosHead の voice_full.py --engine irodori の道を、この作品の規模に縮めた物）。
見本の声（refs/<話者>/chosen.wav と ref_text）を SonicForge の clone の声 `Karaage-irodori-<話者>`（rights_confirmed・engine=tts.irodori）にして、
routing.engine=tts.irodori で台詞を読ませ、Haas-ja で書き起こして読みを確かめる。GPU の順番は SonicForge の lease に任せる（他のジョブ・モデルは止めない）。
VRAM が空かないとき（MIN_FREE_GIB 未満）は始める前に待つ。
関門: かなの付け足しの比 > 1.12（混入・暴走）・誤り率 > 0.4（lenient の台詞は 0.8）・1 かな 0.7 秒超（止まらない）は句読点だけ変えて作り直す（最大 --attempts 回）。
 通らなければ最良を rejected として残す（採らない）。ログは <出力>/log.jsonl（追記・再開できる）・採った wav は <出力>/wav/<key>.wav。STOP ファイルで止まる。
環境変数: SONICFORGE_BASE（既定 http://127.0.0.1:9140）・KD_HAAS_*（reading.py）。pyopenjtalk の入った Python で動かす。
使い方: python synth.py <refs フォルダ> <出力フォルダ> [--keys key ...] [--redo] [--attempts 4]"""
import argparse, json, os, pathlib, sys, time, urllib.error, urllib.parse, urllib.request, uuid, wave

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import reading as R  # noqa: E402
from gpu import wait_free  # noqa: E402
from textprep import load_readings, spoken  # noqa: E402

BASE = os.environ.get("SONICFORGE_BASE", "http://127.0.0.1:9140")


def post(path, body, timeout=900):
    req = urllib.request.Request(BASE + path, json.dumps(body).encode(), {"content-type": "application/json"})
    try:
        with urllib.request.urlopen(req, timeout=timeout) as r:
            return json.load(r)
    except urllib.error.HTTPError as e:
        return {"state": "http_error", "error": {"message": e.read().decode()[:600]}}


def wait(res):
    while res.get("state") in ("queued", "running", "pending"):
        time.sleep(2)
        with urllib.request.urlopen(f"{BASE}/addon/v1/jobs/{urllib.parse.quote(res['job_id'], safe='')}", timeout=60) as r:
            res = json.load(r)
    return res


def upload_wav(path):
    b = "----kd" + uuid.uuid4().hex
    body = (f"--{b}\r\nContent-Disposition: form-data; name=\"file\"; filename=\"ref.wav\"\r\nContent-Type: audio/wav\r\n\r\n").encode() + pathlib.Path(path).read_bytes() + f"\r\n--{b}--\r\n".encode()
    req = urllib.request.Request(BASE + "/addon/v1/uploads", body, {"content-type": f"multipart/form-data; boundary={b}"})
    with urllib.request.urlopen(req, timeout=300) as r:
        return json.load(r)


def ensure_voice(sid, refs, existing):
    name = f"Karaage-irodori-{sid}"
    if name in existing:
        return existing[name]["voice_id"], name
    wait_free()
    up = upload_wav(refs / sid / "chosen.wav")
    v = wait(post("/addon/v1/agent/voice/create", {"name": name, "method": "clone", "languages": ["ja"], "upload_id": up.get("upload_id") or up.get("id"),
             "reference_text": json.loads((refs / "index.json").read_text())[sid]["ref_text"], "rights_confirmed": True, "engine": "tts.irodori"}))
    v = v.get("result") if isinstance(v.get("result"), dict) and v["result"].get("voice_id") else v
    if not v.get("voice_id"):
        sys.exit(f"声を作れない: {sid} {str(v)[:300]}")
    return v["voice_id"], name


def variant(t, i):
    """言葉を変えずに句読点だけ変えて別の結果を引く（同じ文・同じ声なら毎回同じ音が返る）"""
    body = t.rstrip("。！？…")
    vs = list(dict.fromkeys([t, "……" + t, t.replace("、", "。"), body + "……", body + "！", "……" + t.replace("、", "。")]))
    return vs[i % len(vs)]


def spoken_sec(path, thresh=0.03):
    import numpy as np
    with wave.open(str(path)) as w:
        sr, ch, sw, raw = w.getframerate(), w.getnchannels(), w.getsampwidth(), w.readframes(w.getnframes())
    if sw == 3:
        b = np.frombuffer(raw, np.uint8).reshape(-1, 3)
        raw = np.concatenate([np.zeros((len(b), 1), np.uint8), b], 1).tobytes(); sw = 4
    x = np.frombuffer(raw, {1: "u1", 2: "<i2", 4: "<i4"}[sw]).astype(np.float32)
    x = x.reshape(-1, ch).mean(1) / float(2 ** (8 * sw - 1))
    win = max(1, int(0.05 * sr))
    if len(x) < win:
        return len(x) / sr
    env = np.sqrt(np.convolve(x * x, np.ones(win) / win, mode="valid"))
    idx = np.where(env > np.sqrt(np.mean(x * x)) * thresh)[0]
    return (idx[-1] + win - idx[0]) / sr if len(idx) else len(x) / sr


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("refs"); ap.add_argument("out")
    ap.add_argument("--keys", nargs="*"); ap.add_argument("--redo", action="store_true")
    ap.add_argument("--attempts", type=int, default=4)
    ap.add_argument("--variant-start", type=int, default=0)
    a = ap.parse_args()
    refs, out = pathlib.Path(a.refs), pathlib.Path(a.out)
    (out / "wav").mkdir(parents=True, exist_ok=True)
    lines = json.loads((HERE / "lines.json").read_text())
    readings = load_readings()
    logp = out / "log.jsonl"
    done = {}
    if logp.exists():
        for l in logp.read_text().splitlines():
            r = json.loads(l)
            done[r["key"]] = r
    existing = {v.get("name"): v for v in post("/addon/v1/agent/voice/list", {}).get("voices", [])}
    vids = {}
    for ln in lines:
        key, sid = ln["key"], ln["speaker"]
        if ln.get("silent") or (a.keys and key not in a.keys) or (key in done and done[key]["status"] == "ok" and not (a.redo and a.keys)):
            continue
        if (out / "STOP").exists():
            print("STOP"); return
        if sid not in vids:
            vids[sid] = ensure_voice(sid, refs, existing)
        vid, vname = vids[sid]
        tts, ref = spoken(ln, readings)
        best = None
        for att in range(a.attempts):
            t = variant(tts, att + a.variant_start)
            wait_free()
            t0 = time.time()
            res = post("/addon/v1/agent/generate", {"task": "speech.tts.synthesize", "content_language": "ja", "quality": "quality",
                       "routing": {"engine": "tts.irodori"}, "input": {"text": t, "voice_id": vid, "emotion": "neutral"}})
            res = wait(res)
            if not res.get("asset_id"):
                cand = {"status": "error", "error": str(res.get("error"))[:300], "tts_text": t}
                best = best or cand; continue
            with urllib.request.urlopen(f"{BASE}/addon/v1/assets/{urllib.parse.quote(res['asset_id'], safe='')}/download", timeout=120) as r:
                data = r.read()
            tmp = out / "tmp.wav"; tmp.write_bytes(data)
            heard = R.haas(tmp)
            cer, ratio, words, added = R.compare_full(ref, heard)
            dur = spoken_sec(tmp)
            nk = max(1, len(R.kana(ref)))
            spc = round(dur / nk, 3)
            lim = 0.8 if ln.get("lenient") else 0.4
            calm = spc <= 0.7 or (nk <= 6 and dur <= 4.0)
            ok = added <= 1.12 and cer <= lim and calm
            cand = {"status": "ok" if ok else "rejected", "tts_text": t, "attempt": att + 1, "elapsed": round(time.time() - t0, 1), "asr": heard, "cer": cer, "added": added,
                    "sec_per_kana": spc, "spoken_sec": round(dur, 2), "misread": [w["surface"] for w in words], "data": data}
            if best is None or best["status"] == "error" or (cand["status"] == "ok" and best["status"] != "ok") or (cand["status"] == best["status"] and cer < best.get("cer", 9)):
                best = cand
            print(key, att + 1, cand["status"], "cer", cer, "added", added, "spc", spc, "|", heard, flush=True)
            if ok and cer <= 0.1:
                break
        data = best.pop("data", None)
        rec = {"key": key, "speaker": sid, "voice": vname, "voice_id": vid, "text": ln["text"], "ref": ref, **best, "at": time.strftime("%F %T")}
        if rec["status"] == "ok":
            (out / "wav" / f"{key}.wav").write_bytes(data)
        elif data:
            (out / "wav" / f"{key}.rejected.wav").write_bytes(data)
        with logp.open("a") as f:
            f.write(json.dumps(rec, ensure_ascii=False) + "\n")


if __name__ == "__main__":
    main()
