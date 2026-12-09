"""Convert installed HUFF565 frames to baseline JPEG and verify the firmware decoder."""
import argparse
import ctypes
import hashlib
import json
from io import BytesIO
from pathlib import Path
import re
import shutil
import sys

from PIL import Image
import build_display_codec_compare as base


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--quality', type=int, default=70)
    parser.add_argument('--output-dir', type=Path,
                        help='Write the verified pack to an alternate directory for comparison')
    parser.add_argument('--fps-overlay', action='store_true',
                        help='Use the existing demo number widget to show measured FPS')
    args = parser.parse_args()
    if not 1 <= args.quality <= 95:
        parser.error('Quality must be between 1 and 95')
    cc = shutil.which('gcc')
    if not cc:
        parser.error('Native GCC is required for decoder verification')
    source = base.RESOURCES / 'huff565'
    resource_name = 'jpeg' if args.quality == 70 else f'jpeg_q{args.quality}'
    output = args.output_dir or base.RESOURCES / resource_name
    if output.resolve() == source.resolve():
        parser.error('The output directory cannot be the HUFF565 source directory')
    for name, quality in (('jpeg', 70), ('jpeg_q35', 35), ('jpeg_q55', 55)):
        if output.resolve() == (base.RESOURCES / name).resolve() and args.quality != quality:
            parser.error(f'The installed {name} directory is reserved for Q{quality}')
    index = (source / 'picture_index.h').read_text(encoding='utf-8')
    section = index.split('display_pictures[] = {', 1)[1].split('};', 1)[0]
    references = [(int(a), int(b)) for a, b in re.findall(r'\{(\d+)u, (\d+)u\}', section)]
    if not references:
        raise ValueError('No source frames')
    original = (source / 'pictures.bin').read_bytes()
    packed, entries, sizes = bytearray(), {}, []
    decoded_digest = hashlib.sha256()
    libraries = []
    with base.decoder_workspace() as stage:
        try:
            huff_lib = base.compile_decoder(cc, stage, 'HUFF565')
            libraries.append(huff_lib)
            huff = base.Decoder(huff_lib, 'HUFF565')
            dll = stage / ('jpeg.dll' if sys.platform == 'win32' else 'jpeg.so')
            import subprocess
            subprocess.run([cc, '-O2', '-Wall', '-Wextra', '-Werror', '-shared',
                            '-DAD1X_DISPLAY_ONLY=1', '-DAD1X_DISPLAY_USE_JPEG=1',
                            '-DAD1X_DISPLAY_JPEG_IDCT_ASM=0',
                            '-I', str(base.DISPLAY), '-I', str(base.CODEC_INCLUDE), str(base.CODEC / 'ui_jpeg.c'),
                            str(base.CODEC / 'tjpgd/tjpgd.c'), '-o', str(dll)], check=True)
            jpeg = ctypes.CDLL(str(dll))
            libraries.append(jpeg)
            callback_type = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.c_void_p,
                                            ctypes.POINTER(ctypes.c_uint16),
                                            *([ctypes.c_uint] * 4))
            jpeg.ui_jpeg_draw.argtypes = [ctypes.c_char_p, ctypes.c_size_t,
                                         callback_type, ctypes.c_void_p]
            jpeg.ui_jpeg_draw.restype = ctypes.c_int
            for number, ref in enumerate(dict.fromkeys(references), 1):
                offset, size = ref
                raw = huff.decode(original[offset:offset + size])
                image = base.as_image(raw)
                stream = BytesIO()
                image.save(stream, format='JPEG', quality=args.quality, subsampling=2,
                           optimize=True, progressive=False)
                data = stream.getvalue()
                with Image.open(BytesIO(data)) as check:
                    if check.size != (base.WIDTH, base.HEIGHT) or check.info.get('progressive'):
                        raise ValueError('Unexpected JPEG format')
                pixels, rectangles, errors = bytearray(len(raw)), [], []

                @callback_type
                def receive(_, block, x, y, width, height):
                    if (x != len(rectangles) % 20 * 16 or y != len(rectangles) // 20 * 16 or
                            width != 16 or height != min(16, base.HEIGHT - y)):
                        errors.append((x, y, width, height))
                        return 0
                    rectangles.append((x, y, width, height))
                    for row in range(height):
                        start = ((y + row) * base.WIDTH + x) * 2
                        for col in range(width):
                            value = block[row * width + col]
                            pixels[start + col * 2] = value >> 8
                            pixels[start + col * 2 + 1] = value & 255
                    return 1

                status = jpeg.ui_jpeg_draw(data, len(data), receive, None)
                if status or errors or len(rectangles) != 220:
                    raise ValueError(f'Firmware JPEG decode failed: frame={number}, status={status}, {errors}')
                decoded_digest.update(pixels)
                if number == 1:
                    # Exercise early input errors, wrong dimensions and callback abort.
                    for bad in (b'', b'not JPEG', data[:40], data[:len(data)//2]):
                        if jpeg.ui_jpeg_draw(bad, len(bad), receive, None) == 0:
                            raise ValueError('Truncated/invalid JPEG was accepted')
                    @callback_type
                    def abort(*_):
                        return 0
                    if jpeg.ui_jpeg_draw(data, len(data), abort, None) == 0:
                        raise ValueError('Output abort was ignored')
                    output.mkdir(parents=True, exist_ok=True)
                    base.as_image(bytes(pixels)).save(output / 'decoded_first_frame.png')
                packed.extend(bytes(-len(packed) % 4))
                entries[ref] = (len(packed), len(data))
                packed.extend(data)
                sizes.append(len(data))
                if number % 100 == 0:
                    print(f'JPEG: {number} unique frames encoded and decoded', flush=True)
        finally:
            if sys.platform == 'win32':
                import _ctypes
                for library in libraries:
                    _ctypes.FreeLibrary(library._handle)
    body = ''.join(f'    {{{a}u, {b}u}},\n' for a, b in (entries[ref] for ref in references))
    index = index.replace('#define DISPLAY_ASSET_CODEC DISPLAY_CODEC_HUFF565',
                          '#define DISPLAY_ASSET_CODEC DISPLAY_CODEC_JPEG\n'
                          f'#define DISPLAY_ASSET_JPEG_QUALITY {args.quality}')
    if args.fps_overlay:
        index, changed = re.subn(r'(DISPLAY_WIDGET_NUMBER,\s*\d+,\s*\d+,\s*)DISPLAY_VALUE_MANUAL',
                                r'\1DISPLAY_VALUE_FPS', index)
        if not changed:
            raise ValueError('No number widget available for the FPS test overlay')
    index = re.sub(r'(#define DISPLAY_ASSET_SIZE )\d+', rf'\g<1>{len(packed)}', index)
    index = re.sub(r'(static const struct display_picture display_pictures\[\] = \{\n).*?(\};)',
                   lambda match: match[1] + body + match[2], index, count=1, flags=re.S)
    (output / 'picture_index.h').write_text(index, encoding='utf-8', newline='\n')
    (output / 'pictures.bin').write_bytes(packed)
    shutil.copy2(source / 'widgets.bin', output / 'widgets.bin')
    report = dict(codec='JPEG', quality=args.quality, subsampling='4:2:0', progressive=False,
                  fps_overlay=args.fps_overlay,
                  dimensions=[base.WIDTH, base.HEIGHT], playback_frames=len(references),
                  unique_frames=len(entries), picture_bytes=len(packed),
                  huff565_bytes=len(original), saving_percent=100 * (1-len(packed)/len(original)),
                  min_frame_bytes=min(sizes), max_frame_bytes=max(sizes),
                  picture_sha256=hashlib.sha256(packed).hexdigest(),
                  firmware_decoder_verified_frames=len(entries), blocks_per_frame=220)
    report['decoded_rgb565_sha256'] = decoded_digest.hexdigest()
    (output / 'verification.json').write_text(json.dumps(report, indent=2)+'\n', encoding='ascii')
    print(json.dumps(report, indent=2))


if __name__ == '__main__':
    main()
