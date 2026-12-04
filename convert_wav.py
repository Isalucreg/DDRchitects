
import wave
import struct
from pathlib import Path

files = {
    "EZ.wav": ("easy_audio.h", "easy_samples"),
    "MD.wav": ("medium_audio.h", "medium_samples"),
    "HD.wav": ("hard_audio.h", "hard_samples"),
}

output_dir = Path("include")
output_dir.mkdir(exist_ok=True)

for wav_name, (header_name, array_name) in files.items():
    with wave.open(f"audio/{wav_name}", "rb") as wav:
        assert wav.getnchannels() == 1, f"{wav_name}: must be mono"
        assert wav.getsampwidth() == 2, f"{wav_name}: must be 16-bit"
        assert wav.getframerate() == 44100, f"{wav_name}: must be 44100 Hz"
        assert wav.getcomptype() == "NONE", f"{wav_name}: must be uncompressed PCM"

        frame_count = wav.getnframes()
        raw_data = wav.readframes(frame_count)

    samples = [sample[0] for sample in struct.iter_unpack("<h", raw_data)]

    guard = header_name.upper().replace(".", "_")

    with open(output_dir / header_name, "w") as header:
        header.write(f"#ifndef {guard}\n#define {guard}\n\n")
        header.write("#include <stdint.h>\n\n")
        header.write(f"#define {array_name.upper()}_COUNT {len(samples)}\n")
        header.write(f"static const int16_t {array_name}[] = {{\n")

        for i in range(0, len(samples), 12):
            header.write("    " + ", ".join(map(str, samples[i:i+12])) + ",\n")

        header.write("};\n\n#endif\n")

    print(f"Created include/{header_name}: {len(samples)} samples")

print("All three WAV files converted successfully.")
