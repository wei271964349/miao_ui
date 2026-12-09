"""Build and byte-check indexed DEFLATE assets from the installed HUFF565 frames."""

import argparse
import ctypes
import hashlib
import json
from pathlib import Path
import re
from shutil import which
import subprocess
import sys

import build_display_codec_compare as base
from codec import prepare_indexed, rgb565


class IndexedDecoder:
    def __init__(self, library):
        self.begin = library.ui_indexed_begin
        self.begin.argtypes = [ctypes.c_char_p, ctypes.c_size_t]
        self.strip = library.ui_indexed_strip
        self.strip.argtypes = [ctypes.c_void_p, ctypes.c_int]
        self.frame = ctypes.create_string_buffer(base.WIDTH * base.HEIGHT * 2)

    def decode(self, stream):
        if self.begin(stream, len(stream)):
            raise ValueError("Indexed decoder rejected the frame header")
        for offset in range(0, len(self.frame), base.STRIP_BYTES):
            last = offset + base.STRIP_BYTES == len(self.frame)
            if self.strip(ctypes.byref(self.frame, offset), last):
                raise ValueError(f"Indexed decoder rejected strip {offset // base.STRIP_BYTES}")
        return self.frame.raw


def compile_indexed(cc, stage, colors):
    output = stage / (f"indexed{colors}.dll" if sys.platform == "win32" else f"indexed{colors}.so")
    subprocess.run([
        cc, "-O2", "-Wall", "-Wextra", "-Werror", "-shared", "-I", str(base.DISPLAY), '-I', str(base.CODEC_INCLUDE),
        "-DAD1X_DISPLAY_ONLY=1", f"-DAD1X_DISPLAY_USE_INDEXED{colors}=1",
        *(str(base.CODEC / name) for name in
          ("ui_indexed.c", "uzlib/tinflate.c", "uzlib/adler32.c", "uzlib/crc32.c")),
        "-o", str(output),
    ], check=True)
    return ctypes.CDLL(str(output))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cc", default=which("gcc"), help="Host compiler for the firmware decoder check")
    parser.add_argument("--colors", type=int, choices=(128, 256), action="append",
                        help="Color count to build; omit to build both")
    parser.add_argument("--fps-overlay", action="store_true", help="Bind the demo number widget to FPS")
    args = parser.parse_args()
    if not args.cc:
        parser.error("GCC is required. Pass its path via --cc.")

    source = base.RESOURCES / "huff565"
    index = (source / "picture_index.h").read_text(encoding="utf-8")
    section = index.split("display_pictures[] = {", 1)[1].split("};", 1)[0]
    references = [(int(offset), int(size)) for offset, size in re.findall(r"\{(\d+)u, (\d+)u\}", section)]
    if not references:
        raise ValueError("No HUFF565 playback frames found")
    if args.fps_overlay:
        index, count = re.subn(r"(DISPLAY_WIDGET_NUMBER,\s*\d+,\s*\d+,\s*)DISPLAY_VALUE_MANUAL",
                               r"\1DISPLAY_VALUE_FPS", index)
        if not count:
            raise ValueError("No manual number widget found for the FPS overlay")
    pictures = (source / "pictures.bin").read_bytes()
    libraries = []
    with base.decoder_workspace() as stage:
        try:
            library = base.compile_decoder(args.cc, stage, "HUFF565")
            libraries.append(library)
            huff = base.Decoder(library, "HUFF565")
            images = {ref: base.as_image(huff.decode(pictures[ref[0]:sum(ref)]))
                      for ref in dict.fromkeys(references)}
            for colors in args.colors or (256, 128):
                codec = f"INDEXED{colors}"
                library = compile_indexed(args.cc, stage, colors)
                libraries.append(library)
                decoder = IndexedDecoder(library)
                packets, expected = {}, {}
                for ref, image in images.items():
                    packets[ref], indexed = prepare_indexed(image, colors)
                    expected[ref] = rgb565(indexed.convert("RGB"))
                base.write_pack(codec, index, references, expected, lambda ref, _: packets[ref], decoder,
                                generator=Path(__file__).name)
                output = base.RESOURCES / codec.lower()
                payload = (output / "pictures.bin").read_bytes()
                report = {
                    "codec": codec, "colors": colors, "dimensions": [base.WIDTH, base.HEIGHT],
                    "playback_frames": len(references), "verified_unique_frames": len(images),
                    "picture_bytes": len(payload), "picture_sha256": hashlib.sha256(payload).hexdigest(),
                    "fps_overlay": args.fps_overlay,
                }
                (output / "verification.json").write_text(json.dumps(report, indent=2) + "\n", encoding="ascii")
        finally:
            if sys.platform == "win32":
                import _ctypes
                for library in libraries:
                    _ctypes.FreeLibrary(library._handle)


if __name__ == "__main__":
    main()
