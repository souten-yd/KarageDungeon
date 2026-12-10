#!/usr/bin/env python3
"""refs_gen.py が作った見本の声の候補を測って、良い 1 本（chosen.wav）を選ぶ（ChaosHead の irodori_refs_score.py の方法）。
pyopenjtalk・librosa・numpy・soundfile の入った Python で動かす。Haas は環境変数 KD_HAAS_*（reading.py）。
測るもの: 書き起こしと ref_text のかな誤り率・長さ・先頭と末尾の無音・途中の長い無音・音割れ・RMS・F0 の中央値。
性別の高さ: 説明文が男性・女性と言う話者は F0 中央値が男性 230 Hz 未満・女性 160 Hz 以上でなければ違反（ゴーレム等の年齢なしは見ない）。
選び方: 長さ 2〜10 秒・音割れ 0.1% 未満・先頭の無音 0.8 秒未満・途中の無音 1.5 秒未満 を満たす中で誤り率が最も低い（同率は 6 秒に近い方）。
結果は <出力>/index.json（選んだ理由つき）。--pick id=n で声の高さなど役に合わせて選び直せる。
使い方: python refs_score.py <出力フォルダ> [--pick id=n ...] [話者 id ...]"""
import argparse, json, pathlib, re, shutil, sys
import numpy as np, soundfile as sf

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import reading as R  # noqa: E402
from textprep import apply_dict, clean, load_readings  # noqa: E402

ap = argparse.ArgumentParser()
ap.add_argument("out"); ap.add_argument("--pick", action="append", default=[])
ap.add_argument("speakers", nargs="*")
a = ap.parse_args()
caps = json.loads((HERE / "speakers.json").read_text())
out = pathlib.Path(a.out)
readings = load_readings()
picks = dict(p.split("=") for p in a.pick)
ip = out / "index.json"
index = json.loads(ip.read_text()) if ip.exists() else {}


def measure(p):
    x, sr = sf.read(str(p), always_2d=False)
    if x.ndim > 1:
        x = x.mean(1)
    ab = np.abs(x); frame = int(sr * 0.02); n = len(x) // frame
    env = np.sqrt((x[: n * frame].reshape(n, frame) ** 2).mean(1)) if n else np.zeros(1)
    loud = np.where(env > 0.01)[0]
    lead = float(loud[0] * 0.02) if len(loud) else float(len(x) / sr)
    trail = float((n - 1 - loud[-1]) * 0.02) if len(loud) else float(len(x) / sr)
    gap = cur = 0
    for e in env[loud[0]: loud[-1] + 1] if len(loud) else []:
        cur = cur + 1 if e <= 0.01 else 0
        gap = max(gap, cur)
    return {"sec": round(len(x) / sr, 2), "lead_sec": round(lead, 2), "trail_sec": round(trail, 2), "max_gap_sec": round(gap * 0.02, 2),
            "peak": round(float(ab.max()), 3), "clip_frac": round(float((ab >= 0.999).mean()), 5),
            "rms_db": round(float(20 * np.log10(np.sqrt((x ** 2).mean()) + 1e-9)), 1)}


def timbre(p):
    import librosa
    x, sr = librosa.load(str(p), sr=16000)
    f0, voiced, _ = librosa.pyin(x, fmin=60, fmax=500, sr=sr, frame_length=1024)
    f = f0[voiced & ~np.isnan(f0)]
    return {"f0_median_hz": round(float(np.median(f)), 1) if len(f) else None,
            "centroid_hz": round(float(librosa.feature.spectral_centroid(y=x, sr=sr).mean()), 0)}


def expected_gender(c):
    if re.search(r"女の子|少女|女性", c):
        return "F"
    if re.search(r"男の子|少年|男性", c):
        return "M"
    return None


def gender_bad(g, f0, caption):
    if f0 is None or g is None:
        return False
    m = re.match(r"(\d+)歳", caption)
    if (m and int(m.group(1)) < 18) or "歳くらい" in caption or "岩のよう" in caption:
        return False
    return (g == "M" and f0 >= 230) or (g == "F" and f0 < 160)


for sid, c in caps.items():
    if a.speakers and sid not in a.speakers:
        continue
    d = out / sid
    cands = sorted(d.glob("cand-*.wav"))
    if not cands:
        continue
    ref = apply_dict(clean(c["ref_text"]), readings)
    rows = []
    for p in cands:
        m = measure(p); heard = R.haas(p)
        cer, ratio, words = R.compare(ref, heard); tb = timbre(p)
        viol = [k for k, bad in [("性別の高さ", gender_bad(expected_gender(c["caption"]), tb["f0_median_hz"], c["caption"])), ("長さ", not 2 <= m["sec"] <= 10),
                ("音割れ", m["clip_frac"] >= 0.001), ("先頭無音", m["lead_sec"] >= 0.8), ("途中無音", m["max_gap_sec"] >= 1.5)] if bad]
        rows.append({"file": p.name, "cer": cer, "len_ratio": ratio, "heard": heard, "misread": [w["surface"] for w in words], **m, "violations": viol,
                     "f0_median_hz": tb["f0_median_hz"], "centroid_hz": tb["centroid_hz"]})
    best = min(rows, key=lambda r: (len(r["violations"]), r["cer"], abs(r["sec"] - 6.0)))
    why = f"誤り率 {best['cer']}・{best['sec']} 秒・F0 {best['f0_median_hz']} Hz" + ("・違反なし" if not best["violations"] else "・違反: " + "、".join(best["violations"])) + f"（候補 {len(rows)} 本中の機械の最良）"
    if sid in picks:
        best = rows[int(picks[sid]) - 1]
        why = f"役に合う声の高さで cand-{picks[sid]} を選んだ（機械の最良からの選び直し・誤り率 {best['cer']}・F0 {best['f0_median_hz']} Hz。耳の確認は listen.html）。機械の最良: {why}"
    shutil.copyfile(d / best["file"], d / "chosen.wav")
    index[sid] = {"name": c["name"], "caption": c["caption"], "ref_text": c["ref_text"], "ref_kana_basis": ref, "candidates": rows, "chosen": best["file"], "reason": why,
                  "timbre": {"f0_median_hz": best["f0_median_hz"], "centroid_hz": best["centroid_hz"]}}
    print(sid, c["name"], best["file"], why, flush=True)
    ip.write_text(json.dumps(index, ensure_ascii=False, indent=1))
