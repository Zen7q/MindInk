"""Measure PCM WAV levels without sending audio or printing its content."""

import argparse
import array
import json
import math
import sys
import wave


def analyze_pcm(samples, rate):
    if not samples or rate <= 0:
        raise ValueError("Empty audio or invalid sample rate")
    count = len(samples)
    mean = sum(samples) / count
    rms = math.sqrt(sum(x * x for x in samples) / count)
    peak = max(abs(x) for x in samples)
    window = max(1, rate // 50)
    levels = sorted(
        math.sqrt(
            sum(x * x for x in samples[i : i + window]) / len(samples[i : i + window])
        )
        for i in range(0, count, window)
    )

    def db(value):
        return round(20 * math.log10(value / 32768), 2) if value else None

    return {
        "seconds": round(count / rate, 3),
        "sample_rate": rate,
        "peak_dbfs": db(peak),
        "rms_dbfs": db(rms),
        "dc_percent_full_scale": round(mean / 32768 * 100, 4),
        "near_full_scale_percent": round(
            sum(abs(x) >= 32760 for x in samples) / count * 100, 4
        ),
        "zero_percent": round(sum(x == 0 for x in samples) / count * 100, 4),
        "window_p10_dbfs": db(levels[int((len(levels) - 1) * 0.1)]),
        "window_p90_dbfs": db(levels[int((len(levels) - 1) * 0.9)]),
    }


def audit(path):
    with wave.open(str(path), "rb") as wav:
        if (
            wav.getsampwidth() != 2
            or wav.getnchannels() != 1
            or wav.getcomptype() != "NONE"
        ):
            raise ValueError("Expected mono signed 16-bit PCM WAV")
        rate, frames = wav.getframerate(), wav.getnframes()
        if not 0 < rate <= 192000 or frames > rate * 60:
            raise ValueError("Expected at most 60 seconds of audio")
        raw = wav.readframes(frames)
        if len(raw) != frames * 2:
            raise ValueError("Truncated WAV")
    samples = array.array("h", raw)
    if sys.byteorder != "little":
        samples.byteswap()
    return analyze_pcm(samples, rate)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("wav")
    args = parser.parse_args()
    print(json.dumps(audit(args.wav), indent=2))
