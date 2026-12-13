"""Exercise the production modem FSM with simulated UART/SD, without ESP32 hardware."""
from pathlib import Path
import os
import subprocess
import tempfile

here = Path(__file__).resolve().parent
firmware = here.parents[1]
source = (firmware / "src/modem/A76xxTransport.cpp").read_text()
original = '#include "../voice_notes/Transport.h"'
assert source.count(original) == 1
with tempfile.TemporaryDirectory(prefix="mindink-modem-") as temp:
    temp = Path(temp)
    source = source.replace(original, '#include "Fake.h"')
    source = source.replace('../voice_notes/RecordingSlice.h', str(firmware / 'src/voice_notes/RecordingSlice.h'))
    (temp / "TransportUnderTest.cpp").write_text(source)
    executable = temp / "test"
    subprocess.run([
        os.environ.get("CXX", "clang++"), "-std=c++17", "-Wall", "-Wextra", "-Werror",
        "-fsanitize=address,undefined", f"-I{here}", f"-I{temp}",
        f"-I{firmware / 'src/modem'}", str(here / "main.cpp"), "-o", str(executable),
    ], check=True)
    subprocess.run([str(executable)], check=True)
