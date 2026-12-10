# 声の作り直し（Irodori-TTS）

元の版の声（日本語 TTS が不自然で廃止）を Irodori-TTS で作り直す道具。生成物（wav）は git の外に置く。家のパス・IP・鍵はここに書かない（環境変数）。

| ファイル | 役目 |
|---|---|
| `speakers.json` | 話者 18 人の声の説明（日本語 caption）・見本の文（ref_text）・設定の根拠 |
| `lines.json` | 声の一覧: `key`（機器の素材名 `sfx/<key>.kda`）・話者・台詞・どこで鳴るか。`tts` は読ませ方の工夫（笑い・叫び）、`lenient` は短い叫びで書き起こしの関門をゆるめる印、`silent` は声を作らない行 |
| `readings.json` | 読みの辞書（唐揚げ→からあげ など。長い語から当てる） |
| `refs_gen.py` | Irodori VoiceDesign で見本の声の候補を話者ごとに 3 本（seed 違い・Irodori の venv で） |
| `refs_score.py` | 候補を測って 1 本選ぶ（書き起こしの誤り率・長さ・無音・音割れ・F0）。`--pick id=n` で役に合わせて選び直す |
| `synth.py` | 見本を SonicForge の clone の声 `Karaage-irodori-<話者>` にして全台詞を読ませ、書き起こしで検査し、悪い物は句読点だけ変えて作り直す |
| `finalize.py` | 無音を削り・音量を揃えて 16kHz モノラルの `device/voice_*.wav` に |
| `listen.py` | 聞き比べの頁 `listen.html` |

## 環境変数
`IRODORI_REPO`（Irodori-TTS の checkout）・`HF_HOME`・`HF_HUB_OFFLINE=1`（取得しない）／`SONICFORGE_BASE`（既定 `http://127.0.0.1:9140`）／`KD_HAAS_PY`・`KD_HAAS_WORKER`・`KD_HAAS_MODEL`（書き起こし Haas-ja）／`MIN_FREE_GIB`（GPU の空き待ち・既定 4）。

## 流れ
```
python refs_gen.py  <root>/refs                      # Irodori の venv
python refs_score.py <root>/refs                     # pyopenjtalk・librosa の入った Python
python synth.py <root>/refs <root>/out               # 同上。SonicForge が動いていること
python finalize.py <root>/out
python listen.py <root>
KD_VOICE_DIR=<root>/out/device python3 tools/assets/build.py --only audio   # → out/data/kd/sfx/voice_*.kda
```
GPU の順番は SonicForge の lease に任せ、`refs_gen.py` と声の作成の前だけ VRAM の空きを待つ（他のジョブ・モデルは止めない）。

## 機器での鳴らし方
- 台詞の対応は `lines.json` の `key`。web の `playVoice("mbv_open_<id>.ogg")` は `voice_mbv_open_<id>` へ。
- 中ボスの HP 段階・死亡の共通台詞は web が「台詞は乱数・声は 1 本」だったので、機器では台詞の番号 N（`MBV_LINES.<m|f>_<mid|low|die>[N-1]`）と同じ番号の `voice_mbv_<m|f>_<mid|low|die>_<N>` を鳴らす。
- ニクス（70F）は無言（`voice_mbv_open_mb_nyx` は作らない・鳴らさない）。ただし死亡と HP 段階は男の共通プールが鳴る（web と同じ）。
