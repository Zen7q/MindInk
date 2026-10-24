"""Create a 1s PCM 16kHz/16bit/mono tone, NOT a spoken transcript fixture."""

import math
import struct
import wave
from pathlib import Path

path = Path("data/sample.wav")
path.parent.mkdir(parents=True, exist_ok=True)
with wave.open(str(path), "wb") as audio:
    audio.setparams((1, 2, 16000, 0, "NONE", "not compressed"))
    audio.writeframes(
        b"".join(
            struct.pack("<h", int(1500 * math.sin(2 * math.pi * 440 * i / 16000)))
            for i in range(16000)
        )
    )
print(path)
