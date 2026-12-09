"""Build and byte-check AD15 comparison packs from the installed HUFF565 animation."""

import argparse
from array import array
from contextlib import contextmanager
import ctypes
from io import BytesIO
from pathlib import Path
import re
from shutil import which
import subprocess
import sys
from time import perf_counter
from uuid import uuid4

from PIL import Image

SDK = Path(__file__).resolve().parents[1]
DISPLAY = SDK / "app/src/display"
RESOURCES = DISPLAY / "resources"
CODEC = SDK.parents[2] / "ui_lib/src"
CODEC_INCLUDE = CODEC.parent / "include"
sys.path.insert(0, str(SDK.parents[3] / "UI_EXE/Code"))
import huff565
import webp_lossless

WIDTH, HEIGHT, ROWS = 320, 172, 4
ROW_BYTES = WIDTH * 2
STRIP_BYTES = ROW_BYTES * ROWS
RGB565_RGB = [(value & mask) for mask in (248, 252, 248) for value in range(256)]


@contextmanager
def decoder_workspace():
    stage = SDK / ("display_codec_" + uuid4().hex)
    stage.mkdir()
    try:
        yield stage
    finally:
        for binary in stage.iterdir():
            binary.unlink()
        stage.rmdir()


def compile_decoder(cc, stage, codec):
    name = "ui_webp" if codec == "WEBP" else "ui_huff565"
    binary = stage / (codec + (".dll" if sys.platform == "win32" else ".so"))
    subprocess.run([
        cc, "-O2", "-Wall", "-Wextra", "-Werror", "-shared",
        "-I", str(RESOURCES.parent), "-I", str(DISPLAY), "-I", str(CODEC_INCLUDE),
        "-DAD1X_DISPLAY_ONLY=1", "-DAD1X_DISPLAY_USE_" + codec + "=1",
        str(CODEC / (name + ".c")), "-o", str(binary),
    ], check=True)
    return ctypes.CDLL(str(binary))


class Decoder:
    def __init__(self, library, codec):
        webp = codec == "WEBP"
        self.library = library
        self.begin = library.ui_webp_begin if webp else library.ui_huff565_begin
        self.strip = library.ui_webp_strip if webp else library.ui_huff565_strip
        self.begin.argtypes = [ctypes.c_char_p, ctypes.c_size_t]
        self.strip.argtypes = [ctypes.c_void_p, ctypes.c_int] if webp else [
            ctypes.c_void_p, ctypes.c_uint, ctypes.c_int
        ]
        self.previous = ctypes.create_string_buffer(ROW_BYTES)
        self.frame = ctypes.create_string_buffer(WIDTH * HEIGHT * 2)
        self.webp = webp
        self.restore = None
        if codec == "PREDICT565":
            self.restore = library.ui_predict565_restore
            self.restore.restype = None
            self.restore.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_int]

    def decode(self, stream):
        if self.begin(stream, len(stream)) != 0:
            raise ValueError("Native decoder rejected the picture header")
        for offset in range(0, len(self.frame), STRIP_BYTES):
            dest = ctypes.byref(self.frame, offset)
            last = offset + STRIP_BYTES == len(self.frame)
            result = self.strip(dest, last) if self.webp else self.strip(dest, STRIP_BYTES, last)
            if result:
                raise ValueError(f"Native decoder rejected strip {offset // STRIP_BYTES}")
            if self.restore:
                self.restore(dest, self.previous, offset == 0)
        return self.frame.raw


def as_image(raw):
    pixels = array("H")
    pixels.frombytes(raw)
    if sys.byteorder == "little":
        pixels.byteswap()
    return Image.frombytes("RGB", (WIDTH, HEIGHT), pixels.tobytes(), "raw", "BGR;16")


def median_edge(left, top, diagonal):
    low, high = (left, top) if left < top else (top, left)
    return low if diagonal >= high else high if diagonal <= low else left + top - diagonal


def predict(raw):
    pixels = array("H")
    pixels.frombytes(raw)
    if sys.byteorder == "little":
        pixels.byteswap()
    predicted = array("H")
    for y in range(HEIGHT):
        left = above_left = 0
        if y % ROWS == 0:
            previous = 0
        row = y * WIDTH
        for i in range(row, row + WIDTH):
            top = pixels[i - WIDTH] if y else 0
            if not y:
                guess = left
            elif i == row:
                guess = top
            else:
                guess = (median_edge(left >> 11, top >> 11, above_left >> 11) << 11 |
                         median_edge((left >> 5) & 63, (top >> 5) & 63, (above_left >> 5) & 63) << 5 |
                         median_edge(left & 31, top & 31, above_left & 31))
            pixel = pixels[i]
            previous = (((previous & 0xf800) + (pixel & 0xf800) - (guess & 0xf800)) & 0xf800 |
                        ((previous & 0x07e0) + (pixel & 0x07e0) - (guess & 0x07e0)) & 0x07e0 |
                        ((previous & 31) + (pixel & 31) - (guess & 31)) & 31)
            predicted.append(previous)
            left, above_left = pixel, top
    if sys.byteorder != "little":
        predicted.byteswap()
    return Image.frombytes("RGB", (WIDTH, HEIGHT), predicted.tobytes(), "raw", "BGR;16")


def encode_webp(raw):
    image = as_image(raw).point(RGB565_RGB)
    payload = webp_lossless.encode(image)
    with Image.open(BytesIO(webp_lossless.container(payload))) as decoded:
        if decoded.tobytes() != image.tobytes():
            raise ValueError("Standard WebP decoding changed an RGB channel")
    return payload


def write_pack(codec, index, references, original, encode, decoder, *, generator=Path(__file__).name):
    output = RESOURCES / codec.lower()
    output.mkdir(exist_ok=True)
    packed = bytearray()
    offsets = {}
    started = perf_counter()
    for number, (ref, raw) in enumerate(original.items(), 1):
        stream = encode(ref, raw)
        if decoder.decode(stream) != raw:
            raise ValueError(f"{codec} changed RGB565 pixels in source frame {ref}")
        packed.extend(bytes(-len(packed) % 4))
        offsets[ref] = (len(packed), len(stream))
        packed.extend(stream)
        if number % 100 == 0:
            print(f"{codec}: {number}/{len(original)} frames verified", flush=True)

    body = "".join(f"    {{{offset}u, {size}u}},\n" for offset, size in
                   (offsets[ref] for ref in references))
    header = index.replace("Generated by tools/import_display_pictures.py",
                           f"Generated by tools/{generator}")
    header = header.replace("DISPLAY_CODEC_HUFF565", "DISPLAY_CODEC_" + codec)
    header = re.sub(r"(#define DISPLAY_ASSET_SIZE )\d+", rf"\g<1>{len(packed)}", header)
    header = re.sub(r"(static const struct display_picture display_pictures\[\] = \{\n).*?(\};)",
                    lambda match: match[1] + body + match[2], header, count=1, flags=re.S)
    (output / "widgets.bin").write_bytes((RESOURCES / "huff565" / "widgets.bin").read_bytes())
    (output / "pictures.bin").write_bytes(packed)
    (output / "picture_index.h").write_text(header, encoding="utf-8", newline="\n")
    print(f"{codec}: {len(references)} playback frames, {len(original)} unique, "
          f"{len(packed)} picture bytes, {perf_counter() - started:.1f}s encode + verify", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cc", default=which("gcc"), help="Native GCC used to verify the firmware decoder")
    parser.add_argument("--codec", choices=("PREDICT565", "WEBP", "both"), default="both")
    args = parser.parse_args()
    if not args.cc:
        parser.error("GCC is required. Pass its path via --cc.")

    baseline = RESOURCES / "huff565"
    index = (baseline / "picture_index.h").read_text(encoding="utf-8")
    section = index.split("display_pictures[] = {", 1)[1].split("};", 1)[0]
    references = [(int(offset), int(size)) for offset, size in re.findall(r"\{(\d+)u, (\d+)u\}", section)]
    if not references:
        raise ValueError("No playback entries in the installed HUFF565 index")
    pictures = (baseline / "pictures.bin").read_bytes()
    with decoder_workspace() as stage:
        libraries = []

        def open_decoder(codec):
            library = compile_decoder(args.cc, stage, codec)
            libraries.append(library)
            return Decoder(library, codec)

        try:
            huff = open_decoder("HUFF565")
            original = {ref: huff.decode(pictures[ref[0]:ref[0] + ref[1]])
                        for ref in dict.fromkeys(references)}
            for codec in ("PREDICT565", "WEBP"):
                if args.codec not in (codec, "both"):
                    continue
                if codec == "PREDICT565":
                    print("Training RGB565 prediction codebook", flush=True)
                    output = RESOURCES / "predict565"
                    output.mkdir(exist_ok=True)
                    images = {ref: predict(raw) for ref, raw in original.items()}
                    palette, lengths = huff565.train(images.values())
                    encoder = huff565.encoder(palette, lengths)
                    (output / "huff565_codebook.h").write_text(
                        huff565.codebook_header(palette, lengths), encoding="ascii", newline="\n")
                    decoder = open_decoder(codec)
                    write_pack(codec, index, references, original,
                               lambda ref, _: b"P565" + encoder(images[ref])[4:], decoder)
                else:
                    decoder = open_decoder(codec)
                    write_pack(codec, index, references, original,
                               lambda _, raw: encode_webp(raw), decoder)
        finally:
            if sys.platform == "win32":
                import _ctypes
                for library in libraries:
                    _ctypes.FreeLibrary(library._handle)


if __name__ == "__main__":
    main()
