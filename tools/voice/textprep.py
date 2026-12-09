"""台詞の読ませ方: readings.json（長い語から）を当てて、かなに寄せた読みの基準（ref）と、TTS へ渡す文を作る。"""
import json, pathlib, re

HERE = pathlib.Path(__file__).resolve().parent


def load_readings(path=None):
    p = pathlib.Path(path) if path else HERE / "readings.json"
    return sorted(((r["term"], r["reading"]) for r in json.loads(p.read_text())["readings"]), key=lambda x: -len(x[0]))


def apply_dict(t, readings):
    for term, reading in readings:
        t = t.replace(term, reading)
    return t


def clean(t):
    """先頭の記号を落とす（Irodori は先頭の句読点で乱れやすい）"""
    return re.sub(r"^[\s。、…]+", "", t).strip()


def spoken(line, readings):
    """(TTS へ渡す文, 読みの基準)。tts があればそれ（表記の工夫）、無ければ表示文。どちらも辞書を当てる"""
    t = line.get("tts") or line["text"]
    t = t.replace("!", "！").replace("?", "？").replace("~", "ー")
    t = apply_dict(clean(t), readings)
    return t, t
