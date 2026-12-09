#!/usr/bin/env python3
"""採った台詞の wav（<out>/wav/<key>.wav）を機器用に仕上げて <out>/device/<key>.wav（16kHz モノラル 16bit）へ置く。
 - 頭と尻の無音を削る（50 ms の RMS が全体の 3% 未満の所。前後 40 ms を残す）・尻に 30 ms のフェード
 - 声の大きさを揃える（声のある所の RMS を -20 dBFS に。ピークは 0.95 以下に収める）
 tools/assets/build.py は KD_VOICE_DIR にこのフォルダを渡すと voice_*.wav を sfx/voice_*.kda（KDA1）にする（docs/ASSETS.md）。
使い方: python finalize.py <out>   （numpy・soundfile・ffmpeg が要る）"""
import json, pathlib, subprocess, sys, tempfile
import numpy as np, soundfile as sf

out = pathlib.Path(sys.argv[1])
dev = out / "device"; dev.mkdir(exist_ok=True)
SR = 16000
rows = []
for p in sorted((out / "wav").glob("voice_*.wav")):
    if p.name.endswith(".rejected.wav"):
        continue
    x, sr = sf.read(str(p), always_2d=False)
    if x.ndim > 1:
        x = x.mean(1)
    with tempfile.TemporaryDirectory() as td:   # 16k へ（ffmpeg の既定のローパスつき）
        t = pathlib.Path(td) / "in.wav"; sf.write(str(t), x.astype(np.float32), sr, subtype="FLOAT")
        o = pathlib.Path(td) / "o.wav"
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", str(t), "-ac", "1", "-ar", str(SR), "-sample_fmt", "flt", str(o)], check=True)
        y, _ = sf.read(str(o), always_2d=False)
    win = int(0.05 * SR)
    env = np.sqrt(np.convolve(y * y, np.ones(win) / win, mode="same"))
    idx = np.where(env > np.sqrt(np.mean(y * y)) * 0.03)[0]
    m = int(0.04 * SR)
    a, b = (max(0, idx[0] - m), min(len(y), idx[-1] + m)) if len(idx) else (0, len(y))
    y = y[a:b].copy()
    fade = int(0.03 * SR); y[-fade:] *= np.linspace(1, 0, fade)
    rms = np.sqrt(np.mean(y ** 2)) + 1e-9
    g = 10 ** (-20 / 20) / rms
    g = min(g, 0.95 / (np.abs(y).max() + 1e-9))
    y = np.clip(y * g, -1, 1)
    sf.write(str(dev / p.name), y, SR, subtype="PCM_16")
    rows.append({"key": p.stem, "sec": round(len(y) / SR, 2), "gain_db": round(20 * np.log10(g), 1), "peak": round(float(np.abs(y).max()), 3)})
(dev / "index.json").write_text(json.dumps(rows, ensure_ascii=False, indent=1))
print(len(rows), "本・合計", round(sum(r["sec"] for r in rows), 1), "秒（KDA1 でおよそ", round(sum(r["sec"] for r in rows) * 7.9), "KB）")
