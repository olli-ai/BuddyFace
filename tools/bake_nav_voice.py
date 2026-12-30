#!/usr/bin/env python3
"""Bake what drive mode says: main/generated/nav_voice.bin and nav_voice_clips.h.

    pip install piper-tts scipy
    python tools/bake_nav_voice.py vi_VN-vais1000-medium.onnx [--wav DIR]

The voice is Piper's vi_VN-vais1000-medium (huggingface.co/rhasspy/piper-voices), trained on
the VAIS-1000 corpus, CC BY 4.0. Both files are committed: building the firmware needs none
of this. A sentence is a few clips one after the other ("Còn ba trăm mét," + "rẽ trái"), so
each is spoken here as a phrase of its own.

The .bin, little-endian: "NVC1", the number of clips, then for each its offset in the file and
its samples; then the sound, 16 kHz IMA ADPCM, low half of a byte first, every clip starting
from predictor 0 and step 0. main/nav_voice.c plays it.
"""
import argparse
import struct
import wave
from math import gcd
from pathlib import Path

import numpy as np

RATE = 16000
SLOWER = 1.25        # than the voice's own pace: it is heard once, over an engine
HUNDREDS = ["một", "hai", "ba", "bốn", "năm", "sáu", "bảy", "tám", "chín"]

CLIPS = [
    ("FAR_50", "Còn năm mươi mét,"), ("FAR_100", "Còn một trăm mét,"),
    ("FAR_150", "Còn một trăm năm mươi mét,"), ("FAR_200", "Còn hai trăm mét,"),
    ("FAR_250", "Còn hai trăm năm mươi mét,"), ("FAR_300", "Còn ba trăm mét,"),
    ("FAR_350", "Còn ba trăm năm mươi mét,"), ("FAR_1000", "Còn một ki lô mét,"),
    ("LEFT", "Rẽ trái."), ("RIGHT", "Rẽ phải."),
    ("SLIGHT_LEFT", "Chếch sang trái."), ("SLIGHT_RIGHT", "Chếch sang phải."),
    ("STRAIGHT", "Đi thẳng."), ("BACK", "Quay đầu xe."), ("ROUNDABOUT", "Vào vòng xoay."),
    ("EXIT_1", "Ra lối thứ nhất."), ("EXIT_2", "Ra lối thứ hai."), ("EXIT_3", "Ra lối thứ ba."),
    ("EXIT_4", "Ra lối thứ tư."), ("EXIT_5", "Ra lối thứ năm."), ("EXIT_6", "Ra lối thứ sáu."),
    ("TO_PLACE", "Đến nơi."), ("ARRIVING", "Sắp đến nơi."), ("TURN", "Đến chỗ rẽ."),
    ("NEXT", "Tiếp theo,"),
    ("AHEAD", "Phía trước"),
    *[(f"AHEAD_{i + 1}00", f"Phía trước {h} trăm mét") for i, h in enumerate(HUNDREDS)],
    ("AHEAD_1000", "Phía trước một ki lô mét"),
    ("CAMERA", "Có camera."), ("POLICE", "Có cảnh sát."), ("ACCIDENT", "Có tai nạn."),
    ("TRAFFIC", "Có kẹt xe."), ("WORKS", "Có công trường."), ("CLOSED", "Đường bị cấm."),
    ("BUMP", "Đường xấu."), ("CURVE", "Có khúc cua."), ("JUNCTION", "Có giao lộ."),
    ("PEOPLE", "Có người đi bộ."), ("RAILWAY", "Có đường sắt."), ("LIGHT", "Có đèn giao thông."),
    ("CAR", "Có xe đang dừng."), ("CAREFUL", "Chú ý phía trước."),
    ("SPEEDING", "Bạn đang chạy quá tốc độ."),
    ("LINKED", "Đã kết nối điện thoại."), ("LOST", "Mất kết nối điện thoại."),
]

STEPS = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66,
         73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408,
         449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066,
         2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630,
         9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767]
MOVE = [-1, -1, -1, -1, 2, 4, 6, 8]


def adpcm(pcm):
    """What the decoder in nav_voice.c undoes; returns the bytes and what it will play."""
    pred, idx, codes, heard = 0, 0, [], []
    for s in pcm:
        step, d, code = STEPS[idx], int(s) - pred, 0
        if d < 0:
            code, d = 8, -d
        delta = step >> 3
        for bit, part in ((4, step), (2, step >> 1), (1, step >> 2)):
            if d >= part:
                code |= bit
                d -= part
                delta += part
        pred = max(-32768, min(32767, pred - delta if code & 8 else pred + delta))
        idx = max(0, min(88, idx + MOVE[code & 7]))
        codes.append(code)
        heard.append(pred)
    if len(codes) & 1:
        codes.append(0)
    return bytes(a | b << 4 for a, b in zip(codes[::2], codes[1::2])), np.array(heard, np.int16)


def tidy(x, rate):
    """To 16 kHz, the silence off both ends, and every clip equally loud."""
    from scipy.signal import resample_poly
    g = gcd(RATE, rate)
    x = resample_poly(x, RATE // g, rate // g)
    win = RATE // 100
    level = np.sqrt(np.convolve(x * x, np.ones(win) / win, "same"))
    loud = np.flatnonzero(level > level.max() * 0.02)
    x = x[max(0, loud[0] - win):loud[-1] + 3 * win].copy()
    fade = np.linspace(0, 1, win // 2)
    x[:len(fade)] *= fade
    x[-len(fade):] *= fade[::-1]
    voiced = np.sqrt(np.convolve(x * x, np.ones(win) / win, "same"))
    x *= 0.16 / np.sqrt(np.mean(x[voiced > voiced.max() * 0.1] ** 2))
    over = np.abs(x) > 0.6                              # round the few peaks off, do not clip them
    x[over] = np.sign(x[over]) * (0.6 + 0.3 * np.tanh((np.abs(x[over]) - 0.6) / 0.3))
    return np.round(x * 32767).astype(np.int16)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("model")
    ap.add_argument("--wav", type=Path, help="also write each clip here, to listen to")
    args = ap.parse_args()
    from piper_tts import PiperVoice, SynthesisConfig
    voice = PiperVoice.load(args.model)

    out = Path(__file__).resolve().parent.parent / "main" / "generated"
    sound, table, at = b"", b"", 8 + 8 * len(CLIPS)
    for name, text in CLIPS:
        chunks = list(voice.synthesize(text, SynthesisConfig(length_scale=SLOWER)))
        raw = np.concatenate([c.audio_float_array for c in chunks]).astype(np.float64)
        pcm = tidy(raw, chunks[0].sample_rate)
        packed, heard = adpcm(pcm)
        noise = np.sqrt(np.mean((pcm.astype(float) - heard) ** 2))
        print(f"{name:13} {len(pcm) / RATE:4.2f} s  peak {np.abs(pcm).max():5}  "
              f"snr {20 * np.log10(np.sqrt(np.mean(pcm.astype(float) ** 2)) / noise):4.1f} dB")
        table += struct.pack("<II", at + len(sound), len(pcm))
        sound += packed
        if args.wav:
            args.wav.mkdir(parents=True, exist_ok=True)
            with wave.open(str(args.wav / f"{name}.wav"), "wb") as w:
                w.setnchannels(1); w.setsampwidth(2); w.setframerate(RATE)
                w.writeframes(heard.tobytes())
    (out / "nav_voice.bin").write_bytes(b"NVC1" + struct.pack("<I", len(CLIPS)) + table + sound)
    lines = "".join(f"    NAV_CLIP_{n + ',':14} /* {t} */\n" for n, t in CLIPS)
    (out / "nav_voice_clips.h").write_text(
        "/* Generated by tools/bake_nav_voice.py, in the order of nav_voice.bin. */\n#pragma once\n\n"
        "typedef enum {\n" + lines + "    NAV_CLIP_COUNT\n} nav_clip_t;\n", encoding="utf-8", newline="\n")
    print(f"{len(CLIPS)} clips, {len(sound) / 1024:.0f} KB, {len(sound) * 2 / RATE:.0f} s")


if __name__ == "__main__":
    main()
