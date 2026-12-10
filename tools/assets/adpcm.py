"""IMA-ADPCM（KDA1）の Python 版。src/pure/Adpcm.h と同じ手順（bit 単位で一致）。試験の基準と、g++ が無いときの退避に使う。"""
import array
import struct

BLOCK_BYTES = 256
SAMPLES_PER_BLOCK = (BLOCK_BYTES - 4) * 2 + 1  # 505
STEP = [
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118,
    130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060,
    1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484,
    7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767,
]
ADJ = [-1, -1, -1, -1, 2, 4, 6, 8]


def _clamp16(v):
    return -32768 if v < -32768 else (32767 if v > 32767 else v)


def _clamp_idx(i):
    return 0 if i < 0 else (88 if i > 88 else i)


def encode_block(samples, index):
    """samples: 505 個の int。戻り値 (256 バイト, 次の index)"""
    pred = samples[0]
    idx = _clamp_idx(index)
    out = bytearray(struct.pack("<hBB", pred, idx, 0))
    for i in range(BLOCK_BYTES - 4):
        byte = 0
        for h in range(2):
            s = samples[1 + i * 2 + h]
            step = STEP[idx]
            diff = s - pred
            sign = 0
            if diff < 0:
                sign = 8
                diff = -diff
            code = 0
            vp = step >> 3
            if diff >= step:
                code |= 4; diff -= step; vp += step
            step >>= 1
            if diff >= step:
                code |= 2; diff -= step; vp += step
            step >>= 1
            if diff >= step:
                code |= 1; vp += step
            pred = _clamp16(pred - vp if sign else pred + vp)
            code |= sign
            idx = _clamp_idx(idx + ADJ[code & 7])
            byte |= code << (h * 4)
        out.append(byte)
    return bytes(out), idx


def decode_block(blk):
    pred = struct.unpack_from("<h", blk, 0)[0]
    idx = _clamp_idx(blk[2])
    out = [pred]
    for i in range(4, BLOCK_BYTES):
        for h in range(2):
            code = (blk[i] & 15) if h == 0 else (blk[i] >> 4)
            step = STEP[idx]
            vp = step >> 3
            if code & 4: vp += step
            if code & 2: vp += step >> 1
            if code & 1: vp += step >> 2
            pred = _clamp16(pred - vp if code & 8 else pred + vp)
            idx = _clamp_idx(idx + ADJ[code & 7])
            out.append(pred)
    return out


def kda_header(rate, blocks, loop_start, total=None):
    return b"KDA1" + struct.pack("<IIHHIIII", rate, blocks, BLOCK_BYTES, SAMPLES_PER_BLOCK, loop_start, blocks,
                                 blocks * SAMPLES_PER_BLOCK if total is None else total, 0)


def encode_kda(pcm_s16le, rate=16000, loop_start=0, pad=False):
    """pcm: s16le の bytes。pad=False（BGM）: 505 サンプル未満の端数は捨てる。pad=True（効果音）: 0 で最後のブロックまで埋め、
    見出しの総サンプル数は本当の数。KDA1 のファイル全体を返す"""
    a = array.array("h")
    a.frombytes(pcm_s16le[: len(pcm_s16le) // 2 * 2])
    real = len(a)
    if pad and real % SAMPLES_PER_BLOCK:
        a.extend([0] * (SAMPLES_PER_BLOCK - real % SAMPLES_PER_BLOCK))
    blocks = len(a) // SAMPLES_PER_BLOCK
    if blocks == 0:
        raise ValueError("短すぎる")
    if loop_start >= blocks:
        loop_start = 0
    out = bytearray(kda_header(rate, blocks, loop_start, real if pad else None))
    idx = 0
    for b in range(blocks):
        blk, idx = encode_block(a[b * SAMPLES_PER_BLOCK:(b + 1) * SAMPLES_PER_BLOCK], idx)
        out += blk
    return bytes(out)


def decode_kda(data):
    assert data[:4] == b"KDA1"
    blocks = struct.unpack_from("<I", data, 8)[0]
    a = array.array("h")
    for b in range(blocks):
        a.extend(decode_block(data[32 + b * 256: 32 + (b + 1) * 256]))
    return a.tobytes()
