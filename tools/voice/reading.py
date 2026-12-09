"""読み（かな）の道具（ChaosHead の tools/audio_v2/reading.py を写して環境変数名だけ変えた）。台詞と書き起こしを両方かなに直して比べ、読みの違う語を抜き出す。
- かなは OpenJTalk（pyopenjtalk）の read から作る。書き起こしは Haas-ja（sherpa-onnx・CPU）。
pyopenjtalk の入った Python で動かす。Haas の置き場は環境変数 KD_HAAS_PY / KD_HAAS_WORKER / KD_HAAS_MODEL。"""
import difflib
import json
import os
import re
import subprocess
import tempfile
import pathlib

import pyopenjtalk

# 置き場所は機械ごとに違うので環境変数で渡す（リポジトリに手元のパスを書かない）
#   KD_HAAS_PY: Haas-ja の venv の python / KD_HAAS_WORKER: asr_sherpa_worker.py / KD_HAAS_MODEL: モデルのフォルダ
HAAS_PY = os.environ.get("KD_HAAS_PY", "")
HAAS_WORKER = os.environ.get("KD_HAAS_WORKER", "")
HAAS_MODEL = os.environ.get("KD_HAAS_MODEL", "")
KANJI = re.compile(r"[一-龠々〆ヵヶ]")
PUNCT = re.compile(r"[\s、。！？!?…・「」『』《》〈〉（）()「」,.ー―\-~〜♪．，：；:;‥]")  # ． は pyopenjtalk が . を書き換えた形（書き起こしの間 "..." が長さに数えられ、正しい声を暴走と誤判定した・2026-12-08）


def hira(s):
    return "".join(chr(ord(c) - 0x60) if "ァ" <= c <= "ヶ" else c for c in s)


def tokens(text):
    out = []
    for n in pyopenjtalk.run_frontend(text):
        surf, read = n["string"], n.get("read") or n.get("pron") or n["string"]
        if read == "、" or not read.strip("’"):
            read = surf
        out.append((surf, hira(read.replace("’", ""))))
    return out


def kana(text):
    """比べる用のかな（ひらがな・記号と長音を除く）"""
    return PUNCT.sub("", "".join(r for _, r in tokens(text)))


def write_down(text):
    """漢字を含む語を読みのひらがなに書き下す"""
    return "".join(r if KANJI.search(s) else s for s, r in tokens(text))


def compare(ref, heard):
    """(誤り率, 長さの比, 違う語の一覧)。誤り率はかなの編集距離 / 元のかなの長さ"""
    cer, ratio, words, _ = compare_full(ref, heard)
    return cer, ratio, words


def compare_full(ref, heard):
    """compare に「付け足しの比」を加えたもの: (誤り率, 長さの比, 違う語の一覧, 付け足しの比)。
    付け足しの比 = (元のかな + 元に無い所へ足されたかな) / 元のかな。混入・暴走はこれで見る。
    長さの比は読みの違い（灯を「ひ」でなく「あかり」・退け/引けの書き分け）でも伸び、正しい声を
    暴走と誤判定した（2026-12-08 Irodori 全台詞の 10 件）。置き換えは誤り率の側で見る。"""
    rt = [(s, PUNCT.sub("", r)) for s, r in tokens(ref)]
    rk = "".join(r for _, r in rt)
    hk = kana(heard or "")
    sm = difflib.SequenceMatcher(None, rk, hk, autojunk=False)
    edits = 0
    inserted = 0
    spans = []
    for op, i1, i2, j1, j2 in sm.get_opcodes():
        if op == "equal":
            continue
        edits += max(i2 - i1, j2 - j1)
        if op == "insert":
            inserted += j2 - j1
        spans.append((i1, i2, hk[j1:j2]))
    # かなの位置から元の語へ戻す
    bounds, pos = [], 0
    for s, r in rt:
        bounds.append((pos, pos + len(r), s, r)); pos += len(r)
    words = []
    for i1, i2, heard_part in spans:
        hit = [b for b in bounds if b[0] < max(i2, i1 + 1) and b[1] > i1 and b[3]]
        if not hit:
            continue
        surf = "".join(b[2] for b in hit)
        words.append({"surface": surf, "expected": "".join(b[3] for b in hit), "heard": heard_part})
    n = max(1, len(rk))
    return round(edits / n, 3), round(len(hk) / n, 2), words, round((len(rk) + inserted) / n, 2)


def haas(wav_path):
    """16kHz・モノラル・16bit にして Haas-ja で書き起こす"""
    if not (HAAS_PY and HAAS_WORKER and HAAS_MODEL):
        raise RuntimeError("KD_HAAS_PY・KD_HAAS_WORKER・KD_HAAS_MODEL を設定してください")
    with tempfile.TemporaryDirectory() as td:
        w = pathlib.Path(td) / "a.wav"
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", str(wav_path), "-ar", "16000", "-ac", "1", "-sample_fmt", "s16", str(w)], check=True)
        req = {"audio": str(w), "threads": 4, "model": {"encoder": f"{HAAS_MODEL}/encoder.quantized.onnx", "decoder": f"{HAAS_MODEL}/decoder.onnx",
                                                       "joiner": f"{HAAS_MODEL}/joiner.onnx", "tokens": f"{HAAS_MODEL}/tokens.txt", "feature_dim": 128},
               "route": None, "vad": None, "denoise": None, "min_level_db": -120}
        p = subprocess.run([HAAS_PY, "-I", HAAS_WORKER], input=json.dumps(req), capture_output=True, text=True, timeout=300)
        last = [l for l in p.stdout.splitlines() if l.strip().startswith("{")]
        return json.loads(last[-1]).get("text", "") if last else ""
