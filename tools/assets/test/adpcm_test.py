import math, os, random, subprocess, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import array, adpcm

tmp = sys.argv[1]
enc = os.path.join(tmp, "adpcm_enc")
rng = random.Random(1)
cases = {}
# 正弦波・ノイズ・無音・クリップ（振幅の端）・短い（2 ブロック＋端数）
n = 505 * 40 + 123
cases["sine"] = [int(12000 * math.sin(i * 0.05) + 6000 * math.sin(i * 0.31)) for i in range(n)]
cases["noise"] = [rng.randint(-32768, 32767) for _ in range(505 * 30)]
cases["silence"] = [0] * (505 * 5)
cases["square"] = [32767 if (i // 40) % 2 else -32768 for i in range(505 * 20)]
cases["pad"] = [rng.randint(-3000, 3000) for _ in range(505 * 3 + 77)]
cases["short"] = [rng.randint(-2000, 2000) for _ in range(505 * 2 + 7)]
fail = 0
for name, samples in cases.items():
    raw = array.array("h", samples).tobytes()
    pad = name == "pad"
    pyk = adpcm.encode_kda(raw, 16000, 1 if len(samples) > 505 * 2 and not pad else 0, pad)
    with open(os.path.join(tmp, name + ".raw"), "wb") as f: f.write(raw)
    loop = 1 if len(samples) > 505 * 2 and not pad else 0
    subprocess.check_call([enc, "enc", os.path.join(tmp, name + ".raw"), os.path.join(tmp, name + ".kda"), "16000", str(loop)] + (["pad"] if pad else []))
    ck = open(os.path.join(tmp, name + ".kda"), "rb").read()
    ok1 = ck == pyk
    subprocess.check_call([enc, "dec", os.path.join(tmp, name + ".kda"), os.path.join(tmp, name + ".dec")])
    cd = open(os.path.join(tmp, name + ".dec"), "rb").read()
    pd = adpcm.decode_kda(pyk)
    ok2 = cd == pd
    # 品質: 復号が元に近いこと（正弦は SNR > 25dB）。各ブロックの先頭は厳密一致
    a = array.array("h"); a.frombytes(cd)
    first_ok = all(a[b * 505] == samples[b * 505] for b in range(len(a) // 505))
    msg = ""
    if pad:
        import struct
        tot = struct.unpack_from("<I", pyk, 24)[0]
        okp = tot == len(samples) and len(a) == 505 * 4
        msg = " 総サンプル=%d 埋め=%s" % (tot, okp)
        fail += not okp
    if name == "sine":
        sig = sum(s * s for s in samples[:len(a)]); err = sum((x - y) ** 2 for x, y in zip(samples, a)) or 1
        snr = 10 * math.log10(sig / err); msg = " SNR=%.1fdB" % snr
        if snr < 25: ok2 = False
    print("%-8s 符号器一致=%s 復号一致=%s 先頭厳密=%s%s" % (name, ok1, ok2, first_ok, msg))
    fail += (not ok1) + (not ok2) + (not first_ok)
if fail:
    print("不合格"); sys.exit(1)
