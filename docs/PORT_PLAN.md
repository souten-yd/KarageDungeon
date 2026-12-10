# M5（CoreS3・StopWatch）への移植の設計

元のブラウザ版（`web/index.html`・約 5000 行の JS）を、M5BootLoader のランチャーで動くアプリへ移す。
ランチャーの決まりは souten-yd/M5BootLoader の `docs/app-guide.md`・`docs/rules.md`（必読）。

## 1. 方針（利用者の指示 2026-12-10）

- **遊びやすさ優先。UI/UX は StopWatch・CoreS3 向けに大幅に作り変えてよい。** 画面の設計は Fable。
- **ゲームの中身（ルール・数値・マップ生成・敵・ジョブ・アイテム・中ボス・召喚獣）は元の版に忠実に。** 乱数（mulberry32）とマップ生成は同じ種で同じ結果になること（node で元の JS を動かして突き合わせる）。
- 両機種を同時に作る。1 つのソースから env で作り、機種の違いは `src/Board.h` に集める。
- 素材の 3 つの道（本体・SD・ストリーミング）を最初から。どの道も無くても遊べる（BGM が無いだけ）。
- PR（feat/m5-port）へ区切りごとに push。

## 2. 置き場

| 置き場 | 中身 | 依存 |
|---|---|---|
| `core/` | ゲームの中身（純粋な C++17。Arduino・M5 に依らない） | なし |
| `ui/` | 画面（描画と入力の解釈）。`lgfx::LGFX_Sprite` へ描く。機種の違いは `Board.h` の値で | core・M5GFX |
| `src/` | 機器の glue（`main.cpp`・`Board.h`・音・素材・保存・入力の読み取り） | ui・core・M5Unified・shim |
| `shim/` | ランチャーの shim（M5BootLoader から写す。手で直さない） | |
| `tools/assets/` | 素材の変換（`web/assets`・`web/audio` → 機器の形・manifest・本体へ埋め込む header） | Python・ffmpeg |
| `tools/sim/` | host の模擬（core + ui を M5GFX の host 版で動かし、手順の台本どおりに操作して PNG を出す） | cmake |
| `test/` | host の試験（core の単体試験・元の JS との突き合わせ） | cmake・node |
| `docs/` | 設計（この文書・`UI_DESIGN.md`＝Fable） | |

## 3. core と ui の境目

- core は**ターンの離散的な状態**だけを持つ。`kd::Game`（状態）に `Action`（移動 8 方向・待機・攻撃・スキル i・アイテム使用・袋・決定・取消・メニューの選択など）を渡すと、ターンが進み、**出来事の列**（`Event`: 効果音・BGM の切替・ダメージの数字・効果の種類と位置・会話・トースト・画面の遷移）を返す。
- 元の版の時間の演出（敵が順に動く間・tween・パーティクル）は ui が出来事の列から作る。core は時間を持たない（`tick` を持たない）。ただし元の版で「時間でしか起きないこと」があれば core の Action として明示する。
- 保存は core が小さな binary に直列化する（NVS に入れるので **2KB 以下**）。版の番号を先頭に。
- 文言（日本語）は core が出す出来事の中の文字列か、ui の `strings.h`。

## 4. 素材の形

- 画像: `img/<名前>.kds`（見出し `KDS1`・幅・高さ・コマ数・RGB565 リトルエンディアン・透明は 1 色のキー `0xF81F`（マゼンタ）。大きさは ui の設計で決める）。
- 効果音・声: `sfx/<名前>.wav`（16kHz・モノラル・16bit PCM）。
- BGM: `bgm/<名前>.kda`（見出し `KDA1`・16kHz モノラル IMA-ADPCM・ループ点）。8KB/秒。全曲で約 93MB。
- **例外: 背景 3 枚（タイトル・町・クリア）は JPEG**（`img/<機種>/bg_*.jpg`・baseline・品質 72。2026-12-10 承認）。生の RGB565 だと 3 枚で CoreS3 0.46MB・StopWatch 1.3MB になるため。画面に入るとき 1 回だけ PSRAM のスプライトへ展開し、帯へ写す（`src/main.cpp` の `DeviceHost::background`）。
- 本体に埋め込むのは: ui が使う全部の絵（像は 4MB 以下）・効果音。BGM・声・大きな背景は SD かストリーミング。
- `manifest`（パス・大きさ・CRC32）を 1 つ作り、3 つの道で共有。照合はアプリ。
- SD の置き場は `/apps/karaage/data/<パス>`。ControlDeck の `data-index`（CDIDX1）も同じ道具で作る。

## 5. 機器の注意（M5BootLoader の文書より）

- `pio run -t upload` は使わない。書くのは Opus が rules.md の手順で。
- CoreS3 は PSRAM のスプライトへの書き込みが遅い（320×240 の塗りつぶしで 37ms）。内蔵 RAM の帯に描いて送る。StopWatch は変わった所だけ描いて送る。ターン制なので、動きの無い間は描かない。
- 音は `M5.Speaker.playRaw`（ChaosHead の `AudioBank.h` が手本）。BGM は少しずつ読んで流す。戻る前に `M5.Speaker.stop()`。
- id は `karaage`、版は `x.y.z`（`src/Version.h`）。
