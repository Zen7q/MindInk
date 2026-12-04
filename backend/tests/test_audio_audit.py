import math

import pytest
from scripts.audio_audit import analyze_pcm


def test_known_sine_and_clipped_pcm_levels():
    rate = 16000
    samples = [round(16384 * math.sin(2 * math.pi * 1000 * n / rate)) for n in range(rate)]
    stats = analyze_pcm(samples, rate)
    assert stats["seconds"] == 1
    assert stats["peak_dbfs"] == pytest.approx(-6.02, abs=0.01)
    assert stats["rms_dbfs"] == pytest.approx(-9.03, abs=0.01)
    assert stats["near_full_scale_percent"] == 0
    assert stats["dc_percent_full_scale"] == 0
    assert analyze_pcm([32767, -32768] * rate, rate)["near_full_scale_percent"] == 100


def test_silence_and_dc_are_distinct():
    silence = analyze_pcm([0] * 16000, 16000)
    assert silence["rms_dbfs"] is None
    assert silence["zero_percent"] == 100
    dc = analyze_pcm([8192] * 16000, 16000)
    assert dc["dc_percent_full_scale"] == 25
    assert dc["zero_percent"] == 0


def test_empty_audio_is_rejected():
    with pytest.raises(ValueError):
        analyze_pcm([], 16000)
