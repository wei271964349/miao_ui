"""Offline rebuild of the existing V191 Q55 animation from original PNGs."""
import argparse
from concurrent.futures import ProcessPoolExecutor
from io import BytesIO
from pathlib import Path
import re
import sys
import shutil
from PIL import Image

SDK = Path(__file__).resolve().parents[1]
ROOT = SDK.parents[3]
sys.path.insert(0, str(ROOT / "UI_EXE/Code"))
import jpeg444

def encode_job(job):
    i, path, expected = job
    with Image.open(path) as image:
        if image.size != (320, 172):
            raise ValueError(f"Frame {i}: wrong dimensions")
        image = image.convert("RGB")
        buf = BytesIO()
        image.save(buf, "JPEG", quality=55, subsampling=2, optimize=True, progressive=False)
        if buf.getvalue() != expected:
            raise ValueError(f"Frame {i}: original PNG does not match installed 420")
        data = jpeg444.encode(image)
        jpeg444.decode_resource(data, (172, 320))
        return data

def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("frames", type=Path)
    ap.add_argument("output", type=Path)
    ap.add_argument("--workers", type=int, default=4)
    a = ap.parse_args()
    source = SDK / "app/src/display/resources/jpeg_q55"
    index = (source / "picture_index.h").read_text(encoding="utf8")
    section = index.split("display_pictures[] = {", 1)[1].split("};", 1)[0]
    references = [tuple(map(int, x)) for x in re.findall(r"\{(\d+)u, (\d+)u\}", section)]
    original = (source / "pictures.bin").read_bytes()
    jobs = [(i, a.frames / f"frame_{i:04d}.png", original[o:o+n]) for i,(o,n) in enumerate(references)]
    a.output.mkdir(parents=True, exist_ok=False)
    packed, entries, slots = bytearray(), {}, []
    with ProcessPoolExecutor(max_workers=a.workers) as pool:
        for i, blob in enumerate(pool.map(encode_job, jobs), 1):
            if blob not in entries:
                packed.extend(bytes(-len(packed)%4))
                entries[blob] = (len(packed), len(blob))
                packed.extend(blob)
            slots.append(entries[blob])
            if i % 25 == 0 or i == len(jobs):
                print(f"Encoded {i}/{len(jobs)}", flush=True)
    body = "\n" + "".join(f"    {{{o}u, {n}u}},\n" for o,n in slots)
    index = index.replace(section, body, 1)
    index = re.sub(r"(?m)^#define DISPLAY_ASSET_SIZE \d+$", f"#define DISPLAY_ASSET_SIZE {len(packed)}\n#define DISPLAY_ASSET_JPEG_444 1", index)
    (a.output/"pictures.bin").write_bytes(packed)
    (a.output/"picture_index.h").write_text(index, encoding="utf8", newline="\n")
    shutil.copyfile(source/"widgets.bin",a.output/"widgets.bin")
    print(f"{len(slots)} slots, {len(entries)} unique, {len(original)} -> {len(packed)} bytes", flush=True)

if __name__ == "__main__":
    main()
