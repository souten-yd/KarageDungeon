#!/usr/bin/env python3
"""聞き比べの頁を作る（標準ライブラリだけ）。<root>/listen.html に、話者ごとの見本の声の候補（refs/）と全台詞（out/wav/）を ▶ で並べる。
wav は相対パスで参照する（<root>/refs/<話者>/cand-N.wav・<root>/out/wav/<key>.wav）。
使い方: python listen.py <root>   （<root>/refs/index.json と <root>/out/log.jsonl を読む）"""
import html, json, pathlib, sys

root = pathlib.Path(sys.argv[1])
HERE = pathlib.Path(__file__).resolve().parent
speakers = json.loads((HERE / "speakers.json").read_text())
lines = json.loads((HERE / "lines.json").read_text())
index = json.loads((root / "refs/index.json").read_text())
log = {}
for l in (root / "out/log.jsonl").read_text().splitlines():
    r = json.loads(l); log[r["key"]] = r
e = html.escape
secs = []
for sid, sp in speakers.items():
    ix = index.get(sid)
    cands = ""
    if ix:
        for c in ix["candidates"]:
            ch = c["file"] == ix["chosen"]
            cands += (f'<div class="c{" chosen" if ch else ""}"><b>{e(c["file"])}{"（選んだ）" if ch else ""}</b>'
                      f'<audio controls preload="none" src="refs/{sid}/{c["file"]}"></audio>'
                      f'<small>誤り率 {c["cer"]} / {c["sec"]} 秒 / F0 {c["f0_median_hz"]} Hz / 先頭無音 {c["lead_sec"]}'
                      f'{" / 違反: " + "、".join(c["violations"]) if c["violations"] else ""}</small></div>')
    rows = ""
    for ln in lines:
        if ln["speaker"] != sid:
            continue
        r = log.get(ln["key"])
        if ln.get("silent"):
            rows += f'<div class="l"><code>{e(ln["key"])}</code> 「{e(ln["text"])}」 <small>無言（声は作らない）。{e(ln["where"])}</small></div>'
            continue
        au = f'<audio controls preload="none" src="out/wav/{ln["key"]}.wav"></audio>' if r and r["status"] == "ok" else '<b class="bad">未採用</b>'
        rows += (f'<div class="l"><code>{e(ln["key"])}</code> {"<span class=new>新規</span>" if ln.get("new") else ""} 「{e(ln["text"])}」{au}'
                 f'<small>読ませた文: {e((r or {}).get("tts_text", ""))} / 書き起こし: {e((r or {}).get("asr", ""))} / 誤り率 {(r or {}).get("cer")} / {e(ln["where"])}</small></div>')
    secs.append(f'<section><h2>{e(sp["name"])} <small>Karaage-irodori-{sid}</small></h2><p class="cap">{e(sp["caption"])}</p>'
                f'<p class="why">{e(ix["reason"]) if ix else ""}</p>{cands}<h3>台詞</h3>{rows}</section>')
(root / "listen.html").write_text(f'''<!doctype html><html lang="ja"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>伝説の唐揚げダンジョン 声の聞き比べ（Irodori）</title>
<style>body{{font:15px/1.6 sans-serif;max-width:900px;margin:1rem auto;padding:0 1rem;background:#16120c;color:#e8dcc0}}
section{{border:1px solid #4a3d22;border-radius:8px;padding:.6rem 1rem;margin:1rem 0}}h2{{margin:.2rem 0}}h2 small{{color:#998;font-weight:normal}}
.cap,.why,small{{color:#a99}}small{{display:block}}.c{{display:flex;flex-wrap:wrap;align-items:center;gap:.6rem;padding:.2rem 0}}.chosen b{{color:#9f9}}
.l{{padding:.3rem 0;border-top:1px dotted #4a3d22}}audio{{height:32px;vertical-align:middle}}.new{{color:#fc6;font-size:12px}}.bad{{color:#f88}}code{{color:#cb8}}</style>
<h1>伝説の唐揚げダンジョン 声の聞き比べ</h1><p>Irodori-TTS（VoiceDesign で見本の声 → SonicForge の clone の声 → 全台詞）。話者ごとに見本の候補 3 本と全台詞。「新規」は元の版に文が無く作った台詞。</p>
{"".join(secs)}</html>''')
print("wrote", root / "listen.html")
