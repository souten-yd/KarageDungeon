# 素材と機器まわり（platform）

設計の全体は [PORT_PLAN.md](PORT_PLAN.md)。この文書は素材の形・変換の道具・`src/` の部品の使い方。

## 1. 素材の置き場と形

置き場（SD の `/apps/karaage/data/`、ストリーミングの `…/apps/karaage/data/`、ControlDeck の素材の置き場 `data/companion/apps/karaage/data/` は同じ木）。**木の根の下に 1 段 `kd/` がある**（ControlDeck の素材の包みは root の接頭辞が要るため）。アプリは論理パス（`img/cores3/hero.kds`）で呼び、`Assets` が `kd/` を足す。下の表のパスは `kd/` の下:

| パス | 中身 |
|---|---|
| `manifest.txt` | 全素材（パスは `kd/` を除いた論理パス）の一覧。1 行 `<size> <crc32 8 桁 hex> <パス>`（`manifest.txt` 自身は含まない）。照合はアプリ（`Assets`）が行う |
| `img/<機種>/<名前>.kds` | 絵。機種は `cores3` / `stopwatch`（大きさが違う）。名前は `tools/assets/sizes.json` の `images` の名前（`portrait_hero`・`stairs_up` のように元の絵から派生した名前もある） |
| `img/<機種>/bg_*.jpg` | 背景（baseline JPEG・品質 72。M5GFX の `drawJpg` で描く。`Assets::loadBackground`） |
| `sfx/<名前>.kda` | 効果音（ADPCM。最後のブロックは 0 で埋め、見出しの総サンプル数が本当の長さ）。`web/audio/sfx_<名前>.ogg` から。声は `sfx/voice_<名前>.kda`。本体では起動時に PSRAM の PCM へ復号 |
| `bgm/<名前>.kda` | BGM。`web/audio/bgm_<名前>.ogg` から（`bgm/dun_03_b.kda`・`bgm/mb_01.kda`・`bgm/boss.kda` …） |

### KDS1（絵）
12 バイトの見出し + 画素。すべてリトルエンディアン。

| 位置 | 型 | 中身 |
|---|---|---|
| 0 | char[4] | `KDS1` |
| 4 | u16 | 幅（全コマ共通） |
| 6 | u16 | 高さ（全コマ共通） |
| 8 | u16 | コマ数（止まり＋歩きの絵は 2。1 つ目が止まり、2 つ目が歩き。縦に並べる） |
| 10 | u16 | 0 |
| 12〜 | u16 × 幅×高さ×コマ | RGB565（`uint16_t` のまま M5GFX の `pushImage` へ渡せる）。透明は `0xF81F` の 1 色 |

- **足もとはコマの下端の中央**（見出しに足さない）。画面側はそこをマスの下端の中央に合わせて描く。コマの大きさが違う絵（歩きのほうが幅広など）は、変換が下端の中央をそろえた最大の枠へ置いて作る。
- 左向きは描くときに反転する（絵は持たない）。
- 変換（`fit.py`）: 中身の外接の四角の長い辺を `sizes.json` の px に合わせる・歩きは同じ倍率・色に不透明度を掛けてから縮める（ふちが黒くにじまない）・α<128 を透明にする。不透明なのに偶然 `0xF81F` になる画素は `0xF81E` へずらす。

### KDS2（圧縮した絵）
背景の JPEG 以外の絵（キャラ・敵・タイル・アイコンなど）は、KDS1 と KDS2 の小さいほうで書く（`tools/assets/kdfmt.py` の `kds_best`）。KDS2 は 色の表（256 色以下）＋ 連なり（RLE）。機器は `Assets::get()` が読み込みの時に KDS1 の形（RGB565・透明 `0xF81F`・コマは縦並び）へ戻して PSRAM に持つので、画面側（`Image`・`loadImage`）は KDS1 と同じ。復号は純粋な C++（`src/pure/Kds2.h`）。

| 位置 | 型 | 中身 |
|---|---|---|
| 0 | char[4] | `KDS2` |
| 4 | u16 × 3 | 幅・高さ・コマ数（KDS1 と同じ意味） |
| 10 | u16 | 色数（0〜256） |
| 12〜 | u16 × 色数 | パレット（RGB565。透明の色は入れない） |
| 続き | バイト列 | 全画素（コマの順・左上から）の連なり。`0xxxxxxx` = x+1 画素のそのまま（続く x+1 バイトがパレットの番号）／ `10xxxxxx` = 透明が x+1 画素 ／ `11xxxxxx` = 同じ色が x+3 画素（続く 1 バイトが番号） |

- 256 色を超える絵（縮小した AI の絵）は、Pillow の median cut で 256 色へ減らす（画素ごとの誤差の平均は 1 以下・RGB565 の 1 段ほど）。SpriteKiln の絵は元から 256 色以下で、可逆。
- 効果（`build.py` の出力）: 本体へ埋める絵（背景の JPEG 込み）は CoreS3 1.20MB → 0.32MB、StopWatch 2.19MB → 0.54MB。像（Flash の使用）は CoreS3 約 2.0MB、StopWatch 約 2.26MB（上限 4.19MB）。
- 復号の時間: 1 画素 数サイクルの 1 回走査。最大の束（StopWatch の勇者の attack・約 10 万画素）で数 ms、画面の絵 1 枚は 1ms 未満。復号した絵は KDS1 の大きさで PSRAM に持つので、キャッシュの予算（`setBudget`）は復号後の大きさで数える。
- 試験: `tools/assets/test/run.sh`（Python の符号器の画素と C++ の復号が一致するか・壊れた入力を拒むか）。

### キャラの絵の束（`job_<job>_<動作>.kds` と `job_<job>.idx`）
5 ジョブの体の絵（`hero`・`paladin`・`mage`・`summoner`・`unjob`）。SpriteKiln（骨格・3D の形を YAML で書いて CPU で描く道具）の出力が正本で、`assets/sprites/<job>/<board>/<job>.png|json`（atlas ＋ Aseprite 形式の JSON）と `portrait.png` に置く。YAML は `tools/sprites/<job>.yaml`、描き直しは `SPRITEKILN_PY=<venv の python> python3 tools/sprites/render_all.py`（`build.py` は SpriteKiln を要らない）。旧の AI の絵（`hero.kds`・`hero_walk` など）は機器の素材から外した（`sizes.json` の `"device": false`。`tools/mock` の見本だけが読む）。

- **`job_<job>_idle.kds`・`_walk.kds`・`_attack.kds`**: KDS1。動作ごとに 1 つ（動作の中でコマの大きさは同じ。attack は剣で横に広く、idle・walk は狭いので、動作ごとに切る＝1 ファイルにすると StopWatch の本体が 4MB を超えた）。コマの並びは 向き（s,se,e,ne,n）→ コマ。体の高さは CoreS3 約 35px・StopWatch 約 47px。右向き 5 方向だけを持ち、左向きは描くときに左右反転する。
- **`job_<job>.idx`**: 索引 KDX1（リトルエンディアン・114 バイト）。ui は `ui/SpriteSet.h` で読む。

| 位置 | 型 | 中身 |
|---|---|---|
| 0 | char[4] | `KDX1` |
| 4 | u8 | 動作の数（3: idle・walk・attack の順） |
| 5 | u8 | 向きの数（5: s,se,e,ne,n の順） |
| 6 | u16 | 0 |
| 8〜 | 動作ごと 24 バイト × 3 | u8 コマ数・u8 繰り返し（1=繰り返す・0=最後のコマで止まる）・u16 × 8 各コマの ms（使わない分は 0）・u16 幅・u16 高さ（その動作の kds と同じ）・u16 足もとの行 |
| 80〜 | u16 × 15 | 開始コマ（動作 × 向き。その動作の kds の中の番号。向きごとにコマ数だけ続く） |

- コマ数: idle 2・walk 4・attack 4（魔術師・召喚士は専用の attack 3）。描いたコマ（idle 6・walk 8・attack 8）から間引き、間引いた間の時間は残したコマの ms に足す（動作の長さは保つ）。
- 足もと: 反転の軸と足の x はコマの中央。y は「コマの上端から足もとの行」（止まりの足の裏。動作ごとに値が違う）。攻撃で前へ踏み込むと、足はその行より下へはみ出る。描くときは足もとをマスの下端の中央へ合わせる。
- **向き**: core の `dirIdx`（`core/Game.h` の `DIRS`: 0=→ 1=↘ 2=↓ 3=↙ 4=← 5=↖ 6=↑ 7=↗）→ 絵の向き: →=e・↘=se・↓=s・↑=n・↗=ne、↙=se 反転・←=e 反転・↖=ne 反転。対応は `ui/SpriteSet.h` の 1 か所だけ。`frame(anim, dir8, t_ms)` が（その動作の kds のコマ番号, 反転するか）を返す。
- **召喚獣 5 体**（`summon_ken`・`summon_ryu`・`summon_kame`・`summon_hotori`・`summon_kitsune`）も同じ形: `summon_<id>_idle.kds`・`_walk.kds`・`_attack.kds` と `summon_<id>.idx`（KDX1。`SpriteSet` でそのまま読める）。体の中身の長辺は CoreS3 28px・StopWatch 38px（`sizes.json` の summon）。コマ数は idle 2・walk 4・attack はケン 4・リュウ 5・カメ 5・ホトリ 5・キツネ 4（描いた数に近いまま）。町の召喚獣舎の一覧の小さな絵は **`summon_<id>_icon.kds`**（下向き idle の 1 コマ・長辺 24px／32px＝icon の大きさ）。旧の `summon_<id>.kds`（AI の絵）は機器の素材から外した（`"device": false`）。
- 大きな絵（ジョブ選択）: `portrait_<job>.kds`（1 コマ。名前は従来のまま。s 向き・idle の 1 コマで、中身の長辺が CoreS3 64px・StopWatch 96px）。
- 大きさ: 束の 3 つの kds も KDS2 で書く（上の数字は KDS2 のあと）。

### KDA1（BGM・効果音）
16kHz モノラル IMA-ADPCM。ブロック単位で途中から読める。32 バイトの見出し + 256 バイトのブロック × `blockCount`。

| 位置 | 型 | 中身 |
|---|---|---|
| 0 | char[4] | `KDA1` |
| 4 | u32 | サンプルレート（16000） |
| 8 | u32 | ブロック数 |
| 12 | u16 | 1 ブロックのバイト数（256） |
| 14 | u16 | 1 ブロックのサンプル数（505） |
| 16 | u32 | ループの頭（ブロック番号。曲の終わりの次はここへ戻る） |
| 20 | u32 | ループの終わり（ブロック番号の次。今は `blockCount`） |
| 24 | u32 | 総サンプル数（`blockCount × 505`） |
| 28 | u32 | 0 |

ブロック `i` はファイルの `32 + i×256` から。ブロックの中身: `int16` 予測値（= そのブロックの先頭サンプルそのもの）・`u8` index・`u8` 0・252 バイトの 4bit（**下位の nibble が先**）= 計 505 サンプル。index は前のブロックの終わりから続けるが、見出しに持つので各ブロックは単独で復号できる。標準の IMA-ADPCM（ステップ表 89 個）。BGM は曲の終わりの 505 サンプル未満の端数を捨てる（ループがちょうどブロック境界になる）。効果音は最後を 0 で埋め、総サンプル数（位置 24）が本当の長さ。1 秒 ≒ 7.9KB。符号・復号は `src/pure/Adpcm.h`（本体と道具で共有）と `tools/assets/adpcm.py`（Python 版）で、bit 単位で一致する。

### manifest と目録（CDIDX1）
- `manifest.txt`: 上のとおり。ストリーミングでも SD でも本体でも同じ物を読む。
- `out/data-index.txt`: ControlDeck の `data-index` と同じ形（`CDIDX1 count= bytes= rev= root=/apps/karaage/data last=manifest.txt` の次に `<size> <crc32> <パス>` をパスのバイト順で）。ControlDeck は素材の zip を取り込むと自分で作り直すので、これは SD への差分更新の手元の確認・照合用。`last=kd/manifest.txt`（manifest を最後に置く）は ControlDeck 側の `apps.APPS` の `sd_last` に書く。

## 2. 変換の道具 `tools/assets/`

必要な物: Python3・PIL・ffmpeg・g++（BGM の符号化の高速版。無ければ Python の符号器で作る＝遅い）。外部から取得しない。

```
python3 tools/assets/build.py                # 全部作る（out/data・out/data-index.txt・out/<機種>/builtin_assets.h）
python3 tools/assets/build.py --only images  # images | audio | meta
python3 tools/assets/build.py --force        # 作り済みも作り直す
python3 tools/assets/fit.py                  # 機種ごとの絵の大きさの見積り
tools/assets/test/run.sh                     # host 試験（ADPCM の C++ と Python の bit 一致・見出しの読み取り・CRC32）
```

- 絵の大きさは `tools/assets/sizes.json`（画面の設計者 Fable の表。docs/UI_DESIGN.md 9・10 章）。処理は `tools/assets/fit.py`（見本 `tools/mock` と同じ関数。`build.py` はそれを呼ぶだけ）。表を書き換えて `build.py --only images` を流せば作り直す。`python3 tools/assets/fit.py` は機種ごとの見積りの表を出す。class に `"builtin": false` を書くと本体へ埋めない（既定は埋める）。
- BGM のループの頭は `tools/assets/loops.json`（秒）。
- 声（`sfx/voice_*.kda`）は Irodori で作り直した物（道具は `tools/voice/README.md`）。`web/audio` の外に置く: 環境変数 `KD_VOICE_DIR`（`tools/voice/finalize.py` の出力 `device/`）の `voice_*.wav|ogg|flac` を拾い、同じ名の `web/audio` の声（元の版の `voice_grandma_die`）は置き換える。`KD_VOICE_DIR=… python3 tools/assets/build.py --only audio`。声は本体へ埋めない（`is_builtin`）。`web/audio` が無くても `KD_VOICE_DIR` だけで声は作れる。
- 作り済みは更新時刻と設定の印（`.stamp`）で飛ばす。`.stamp` は配布の木から外れる（manifest・目録に載らない）。
- `out/` は git に入れない。`builtin_assets.h`（絵＋効果音の C の配列。約 7MB の文字）も生成物で、`pio run` の前処理（`tools/assets/pio_pre.py`）が無ければ作る。素材・`sizes.json` を変えたら `build.py` を手で流してから `pio run`。

## 3. 本体・SD・ストリーミング

| 道 | 中身 |
|---|---|
| 本体 | 絵（背景の JPEG も）・効果音（ADPCM。声は除く）・`manifest.txt`。大きさは `build.py` が表示する（CoreS3 0.93MB・StopWatch 1.36MB） |
| SD（CoreS3） | 全部（`out/data/` を `/apps/karaage/data/` へそのまま） |
| ストリーミング | 全部（ControlDeck の素材の置き場へ `out/data/` の木を zip で入れる） |

どの道も無くても動く（BGM・背景・声が無いだけ）。

## 4. `src/` の部品（ui/ から使う）

| ファイル | 役目 |
|---|---|
| `Board.h` | 機種の違い（画面の大きさ・キーの有無・論理画面 320×240 の置き位置 `kOriginX/Y`）。IMU の向きは setup() の `M5.Imu.setAxisOrder(...)`（StopWatch だけ。app-guide 2.1）。自分で式を持たない |
| `Assets.h` | `begin()`・`loadImage("hero")`（PSRAM に置いて `Image{w,h,frames,pixels}` を返す。既定で pin。`frame(i)` でコマ）・`loadBackground("bg_title", size)`（JPEG のバイト列）・`get(path, size, pin)`（LRU・予算 3MB）・`readAll`・`readRange`・`rec`（manifest）。照合に落ちたら本体の素材へ落ちる。統計 `crcErrors` `builtinFallbacks` `misses` |
| `Audio.h` | `begin(assets, 設定)`・`preloadSfx()`（ADPCM を PCM へ復号して PSRAM へ）・`playSfx("hit", important)`・`playBgm("dun_03_b")`・`stopBgm()`・`update()`（loop 毎）・`end()`（戻る前）・`setSettings`（BGM/効果音 0..10・消音）。BGM は先読み 8 秒。SD・本体はメインで補充、ストリーミングは別のタスク |
| `Input.h` | 生の出来事の列（`TouchDown/Move/Up`・`KeyDown/Up/Short/Long`・`PowerClick`）。`poll()` を `M5.update()` の後に。タッチは `launcher::touchFix` 済みで画面の座標（論理画面へは `kOriginX/Y` を引く）。CoreS3 はキーを拾わない |
| `Save.h` | NVS `karaage`。`load/store`（中身 2040 バイトまで・CRC・1 つ前の控え）・`loadSettings/storeSettings` |
| `pure/` | `Adpcm.h`・`Formats.h`（Arduino に依らない。host 試験される） |
| `main.cpp` | 試験の画面（素材の道・効果音・BGM・音量・入力・保存）。ゲームの画面ができたら置き換える |

注意:
- SD は画面と同じバス。`Assets`・`Audio` の SD の読みはメインのタスクだけで行う（shim が描画の転送を終わらせてから読む）。ストリーミングの間は、別のタスクの取得と画像の読みが 1 本の mutex で順になる。
- `Assets::get` が返した pointer は pin しない限り次の `get` で消えうる。画面が持ち続ける絵は `loadImage`（既定 pin）で。
- 保存の中身は core が直列化する。2040 バイトを超えない。
- 戻る操作は `Audio::end()`（または `M5.Speaker.stop()`）の後に `launcher::back()`。

## 5. core/ と Release の包み

- `core/`（純粋な C++）は両 env に含まれる（`platformio.ini` の `build_src_filter` と `-Icore`）。両 env の `build_flags` に `-ffp-contract=off`（元の JS と同じ浮動小数）。core の試験は `test/` の cmake（`cmake -S test -B build && cmake --build build && ctest`）。
- `python3 tools/package.py [--build] [--board cores3|stopwatch]` が `dist/<版>/` に `karaage-launcher.bin`（StopWatch）・`karaage-cores3-launcher.bin`・`karaage-data.zip`（素材・決定的）・`manifest.json`（ControlDeck の `apps.import_latest` の形。`data` に root `kd/`・files・bytes・sha256、アイコン 32×32 と色つき）を作る。2 機種を続けて包んでも互いに上書きしない（manifest は合成）。
- ControlDeck 側に `karaage`（repo `souten-yd/KarageDungeon`・boards: stopwatch=`karaage-launcher.bin`・cores3=`karaage-cores3-launcher.bin`）を `apps.APPS` へ足す PR が別に要る。`catalogCrc` は付けない（`manifest.json`/`manifest.bin` の形ではないため）ので、版が変わるたびに素材を取り直す。
