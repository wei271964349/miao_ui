"""Import 320x172 pages and their widgets from the AD15 UI exporter."""
import argparse
import hashlib
from io import BytesIO
import json
from pathlib import Path
import re
import sys
import zlib

from PIL import Image, JpegImagePlugin


JPEG_EXPORTS = {"JPEG_Q70": (70, "jpeg"), "JPEG_Q55": (55, "jpeg_q55"),
                "JPEG_Q55_444": (55, "jpeg_q55_444")}
INDEXED_EXPORTS = {"INDEXED256": 256, "INDEXED128": 128}
Q55_OVERLAY_PLAY_MODE = 0xAD16
STREAM_OVERLAY_PLAY_MODE = 0xAD17


def has_baseline_sof(jpeg):
    """Find the actual SOF marker, skipping length-delimited header segments."""
    offset = 2
    while offset < len(jpeg) and jpeg[offset] == 0xFF:
        while offset < len(jpeg) and jpeg[offset] == 0xFF:
            offset += 1
        if offset + 2 >= len(jpeg):
            return False
        marker = jpeg[offset]
        if marker in (0xDA, 0xD9):
            return False
        length = int.from_bytes(jpeg[offset + 1:offset + 3], "big")
        if length < 2 or offset + 1 + length > len(jpeg):
            return False
        if 0xC0 <= marker <= 0xCF and marker not in (0xC4, 0xC8, 0xCC):
            return marker == 0xC0
        offset += 1 + length
    return False


def check_jpeg_frame(frame, index, enhanced=False):
    try:
        sampling = 2
        if enhanced:
            if (len(frame) < 12 or frame[:4] != b"J444" or frame[4] not in (0, 1)
                    or frame[5:8] != bytes(3)):
                raise ValueError("Invalid J444 header")
            # PAL8 is stored as eight big-endian RGB565 entries.
            frame = frame[8 + 16 * frame[4]:]
            sampling = 0
        if not (frame.startswith(b"\xff\xd8") and frame.endswith(b"\xff\xd9")):
            raise ValueError("Missing JPEG start or end marker")
        if enhanced and not has_baseline_sof(frame):
            raise ValueError("J444 requires a baseline SOF0 frame")
        with Image.open(BytesIO(frame), formats=("JPEG",)) as image:
            if (image.size != (320, 172) or image.mode != "RGB" or image.info.get("progressive")
                    or JpegImagePlugin.get_sampling(image) != sampling
                    or (enhanced and image.bits != 8)):
                mode = "4:4:4" if enhanced else "4:2:0"
                raise ValueError(f"Expected a 320x172 baseline {mode} JPEG")
            image.load()
    except (OSError, ValueError) as error:
        raise ValueError(f"无效的 JPG 背景帧 {index}：{error}") from error


def check_indexed_frame(frame, index, colors):
    start = 4 + 2 * colors
    pixel_count = 320 * 172
    try:
        if len(frame) <= start or not frame.startswith(f"I{colors}".encode("ascii")):
            raise ValueError("签名与调色板档位不符")
        decoder = zlib.decompressobj(-10)
        indices = decoder.decompress(frame[start:], pixel_count + 1)
        if (len(indices) != pixel_count or not decoder.eof or decoder.unconsumed_tail
                or decoder.unused_data or max(indices) >= colors):
            raise ValueError("索引范围、像素数或 DEFLATE 数据长度不符")
    except (ValueError, zlib.error) as error:
        raise ValueError(f"无效的 {colors} 色索引背景帧 {index}：{error}") from error


def array_body(text, name, optional=False):
    match = re.search(rf"\b{name}(?:\s*\[[^\]\n]*\])+[^\n]*=\s*\{{(.*?)\}};", text, re.S)
    if match is None:
        if optional:
            return ""
        raise ValueError(f"Missing export table: {name}")
    return match[1]


def values(text):
    return [int(value, 0) for value in re.findall(r"0[xX][0-9a-fA-F]+|-?\d+", text)]


def decode_jlp(encoded, stride, pixel_count):
    frame_bytes = stride * pixel_count
    stream = encoded.translate(bytes(value ^ 0x6b for value in range(256)))
    pixels = bytearray()
    source = 0
    while source < len(stream):
        control = stream[source]
        source += 1
        count = control & 0x7f
        repeat = bool(control & 0x80)
        size = stride if repeat else count * stride
        if not count or source + size > len(stream) or len(pixels) + count * stride > frame_bytes:
            raise ValueError("Invalid legacy JLP packet")
        data = stream[source:source + size]
        pixels.extend(data * count if repeat else data)
        source += size
    if len(pixels) != frame_bytes:
        raise ValueError("Incorrect pixel count in legacy JLP frame")
    return pixels


def jlp_to_deflate(encoded):
    """Keep legacy opaque JLP import through the supported DEFLATE codec."""
    pixels = decode_jlp(encoded, 2, 320 * 172)
    frame_bytes = len(pixels)
    row_bytes = 320 * 2
    delta = bytearray(pixels)
    for offset in range(row_bytes, frame_bytes, 2):
        pixel = (pixels[offset] << 8) | pixels[offset + 1]
        previous = (pixels[offset - row_bytes] << 8) | pixels[offset - row_bytes + 1]
        red = ((pixel & 0xf800) - (previous & 0xf800)) & 0xf800
        green = ((pixel & 0x07e0) - (previous & 0x07e0)) & 0x07e0
        blue = ((pixel & 0x001f) - (previous & 0x001f)) & 0x001f
        diff = red | green | blue
        delta[offset], delta[offset + 1] = diff >> 8, diff & 0xff
    encoder = zlib.compressobj(9, zlib.DEFLATED, -10)
    return encoder.compress(delta) + encoder.flush()


def frame_references(row, table):
    count, start = row[5], row[9]
    if not count or start < 0 or start + count > len(table):
        raise ValueError(f"Invalid frame list for {row[0]:#x}")
    return tuple(table[start:start + count])


def widget_frame(index, width, height, indices, pixels, stream_start):
    if index < 0 or (index + 1) * 4 > len(indices):
        raise ValueError(f"Invalid widget frame index: {index}")
    offset, alpha, dimensions, flags = indices[index * 4:index * 4 + 4]
    end = offset + (flags & 0xffffff)
    if (not 0 <= offset < end <= stream_start or
            dimensions != (width << 16) | height or flags >> 24 not in (1, 3) or
            (flags >> 24 == 3) != bool(alpha) or (alpha and not offset < alpha < end)):
        raise ValueError(f"Unsupported widget frame: {index}")
    rgb = decode_jlp(pixels[offset:alpha or end], 2, width * height)
    mask = decode_jlp(pixels[alpha:end], 1, width * height) if alpha else None
    return rgb, mask


def text_frame(value, height, color, x, y):
    # Use the same font and scaling as the editor preview.
    sys.path.insert(0, str(Path(__file__).resolve().parents[5] / "UI_EXE/Code"))
    try:
        from ascii_font import render_text
        from codec import rgb565
    finally:
        sys.path.pop(0)
    ink = f"#{(color >> 11) * 255 // 31:02x}{((color >> 5) & 63) * 255 // 63:02x}{(color & 31) * 255 // 31:02x}"
    image = render_text(value, height, ink)
    image = image.crop((max(0, -x), max(0, -y), min(image.width, 320 - x), min(image.height, 172 - y)))
    return image.width, image.height, rgb565(image), image.getchannel("A").tobytes()


def import_widgets(text, rows, pages, table, indices, pixels, stream_start, actions, q55_widgets):
    links = [values(line) for line in array_body(text, "ui_overlays", True).splitlines() if "{" in line]
    hidden_ids = set(values(array_body(text, "ui_hidden_overlays", True)))
    numbers = {row[0]: row for row in
               (values(line) for line in array_body(text, "ui_number_resources", True).splitlines() if "{" in line)}
    text_pattern = r'\{(0x[\da-fA-F]+), (0x[\da-fA-F]+), (\d+), "((?:\\x[\da-fA-F]{2})*)"\}'
    labels = {int(key, 16): (int(color, 16), int(height), bytes.fromhex(label.replace("\\x", "")).decode("ascii"))
              for key, color, height, label in re.findall(text_pattern, array_body(text, "ui_text_resources", True))}
    digit_children = {key + digit for key, number in numbers.items() for digit in range(1, number[5])}
    rows = {row[0]: row for row in rows}
    widgets, images, spans, packed = [], [], {}, bytearray()
    image_groups = {}

    def add_image(rgb, alpha):
        rgb_offset = len(packed)
        packed.extend(rgb)
        alpha_offset = len(packed) if alpha is not None and any(a != 255 for a in alpha) else 0xffffffff
        if alpha_offset != 0xffffffff:
            packed.extend(alpha)
        images.append((rgb_offset, alpha_offset))

    for page, _, _ in pages:
        first = len(widgets)
        for owner, key in links:
            if owner != page or key in digit_children:
                continue
            row = rows[key]
            x, y, width, height = row[1:5]
            minimum = maximum = initial = digits = leading = 0
            kind = "DISPLAY_WIDGET_IMAGE"
            value_source = "DISPLAY_VALUE_MANUAL"
            if key in numbers:
                _, number_page, minimum, maximum, initial, digits, leading, binding = numbers[key]
                if (number_page != owner or not 1 <= digits <= 9 or leading not in (0, 1) or
                        not 0 <= minimum <= initial <= maximum < 10 ** digits or row[5] != 11 or
                        binding not in (0, 1, 2)):
                    raise ValueError(f"Invalid numeric widget: {key:#x}")
                kind = "DISPLAY_WIDGET_NUMBER"
                value_source = ("DISPLAY_VALUE_MANUAL", "DISPLAY_VALUE_BATTERY", "DISPLAY_VALUE_OIL")[binding]
            if key in q55_widgets:
                first_image, image_count, kind = q55_widgets[key]
            elif key in labels:
                color, font_height, label = labels[key]
                width, height, rgb, alpha = text_frame(label, font_height, color, x, y)
                x, y = max(0, x), max(0, y)
                first_image, image_count = len(images), 1
                add_image(rgb, alpha)
            else:
                refs = frame_references(row, table)
                if refs not in image_groups:
                    image_groups[refs] = len(images)
                    for index in refs:
                        add_image(*widget_frame(index, width, height, indices, pixels, stream_start))
                first_image, image_count = image_groups[refs], len(refs)
            if not (0 <= x < x + width * (digits or 1) <= 320 and 0 <= y < y + height <= 172):
                raise ValueError(f"Widget {key:#x} lies outside the screen")
            action = actions.get(page, {}).get(key, 0)
            widgets.append((key, minimum, maximum, initial, first_image, image_count,
                            x, y, width, height, action, kind, digits, leading, value_source,
                            int(key in hidden_ids)))
        count = len(widgets) - first
        if count > 32:
            raise ValueError(f"Page {page:#x} exceeds the 32-widget runtime limit")
        unknown = actions.get(page, {}).keys() - {widget[0] for widget in widgets[first:]}
        if unknown:
            raise ValueError(f"Page {page:#x} has touch actions for unknown widgets: "
                             + ", ".join(f"{key:#x}" for key in sorted(unknown)))
        spans[page] = first, count
    if len(widgets) > 65535 or len(images) > 65535:
        raise ValueError("Widget index limit exceeded")
    return widgets, images, spans, packed


def page_settings(source, pages):
    boot, main = 0x401, 0x40400
    ids = {page for page, _, _ in pages}
    settings = {boot: ("ONCE", main)} if {boot, main} <= ids else {}
    actions = {}
    manifest = source / "pages.json"
    if manifest.exists():
        for page in json.loads(manifest.read_text(encoding="utf-8-sig"))["pages"]:
            key = int(str(page["resource_id"]), 0)
            if key not in ids:
                continue
            if "touch_actions" in page:
                actions[key] = {int(widget, 0): int(str(action), 0)
                                for widget, action in page["touch_actions"].items()}
                if any(not 0 <= action <= 0xffff for action in actions[key].values()):
                    raise ValueError(f"Invalid touch action for page {key:#x}")
            if "play_mode" not in page and "next_page" not in page:
                continue
            mode = page.get("play_mode", "once").upper()
            successor = int(str(page.get("next_page", 0)), 0)
            if mode not in ("AUTO", "HOLD", "ONCE", "LOOP") or (
                    successor and (successor not in ids or mode != "ONCE")):
                raise ValueError(f"Invalid playback configuration for {key:#x}")
            settings[key] = mode, successor
    return settings, actions


def imported_resource_ids(id_text, selected_ids):
    defines = re.findall(
        r"^[ \t]*#define[ \t]+([A-Z_][A-Z0-9_]*)[ \t]+(0[xX][0-9a-fA-F]+)\b"
        r"(?:[ \t]+/\*([^\r\n]*?)\*/)?", id_text, re.M)
    resource_ids = {}
    for symbol, value, name in defines:
        resource_id = int(value, 16)
        if resource_id in selected_ids and not symbol.startswith("DISPLAY_"):
            resource_ids[symbol] = (resource_id, name.strip())
    return resource_ids


def write_index(output, codec, frames, pages, packed_size, widgets, images, spans, widget_size,
                settings, resource_ids):
    lines = "".join(f"    {{{offset}u, {size}u}},\n" for offset, size in frames)
    page_lines = []
    for slot, first, count in pages:
        mode, next_page = settings.get(slot, ("AUTO", 0))
        first_widget, widget_count = spans[slot]
        page_lines.append(f"    {{0x{slot:08X}u, {first}u, {count}u, 0x{next_page:08X}u, "
                          f"{first_widget}u, {widget_count}u, DISPLAY_PLAY_{mode}}},\n")
    widget_lines = "".join("    {" + ", ".join(map(str, row)) + "},\n" for row in widgets) or "    {0},\n"
    image_lines = "".join(f"    {{{rgb}u, {alpha}u}},\n" for rgb, alpha in images) or "    {0},\n"
    resource_defines = []
    for symbol, (resource_id, name) in resource_ids.items():
        comment = f" /* {name} */" if name else ""
        resource_defines.append(f"#define {symbol} 0x{resource_id:08X}{comment}\n")
    quality_define = ""
    if codec in JPEG_EXPORTS:
        quality_define = f"#define DISPLAY_ASSET_JPEG_QUALITY {JPEG_EXPORTS[codec][0]}\n"
        if codec == "JPEG_Q55_444":
            quality_define += "#define DISPLAY_ASSET_JPEG_444 1\n"
        codec = "JPEG"
    (output / "picture_index.h").write_text(
        "/* Generated by tools/import_display_pictures.py. */\n"
        "#ifndef AD1X_DISPLAY_PICTURE_INDEX_H\n#define AD1X_DISPLAY_PICTURE_INDEX_H\n"
        f"#define DISPLAY_ASSET_CODEC DISPLAY_CODEC_{codec}\n"
        f"{quality_define}"
        f"#define DISPLAY_ASSET_SIZE {packed_size}\n"
        f"#define DISPLAY_WIDGET_COUNT {len(widgets)}\n"
        f"#define DISPLAY_WIDGET_ASSET_SIZE {widget_size}\n"
        f"{''.join(resource_defines)}"
        "#ifdef AD1X_DEFINE_PICTURE_INDEX\n"
        "static const struct display_picture display_pictures[] = {\n"
        f"{lines}}};\n\n"
        "static const struct display_page display_pages[] = {\n"
        + "".join(page_lines) + "};\n\n"
        "static const struct display_widget display_widgets[] = {\n"
        f"{widget_lines}}};\n\n"
        "static const struct display_widget_image display_widget_images[] = {\n"
        f"{image_lines}}};\n#endif\n#endif\n", encoding="utf-8", newline="\n")


def import_clip(source, output, slots=None, *, report=print):
    data_text = (source / "all_image_data.h").read_text(encoding="utf-8-sig")
    id_header = source / "all_image_id.h"
    id_text = id_header.read_text(encoding="utf-8-sig", errors="replace") if id_header.is_file() else ""
    text = id_text if "#define AD15_IMAGE_TABLES_DEFINED" in id_text else data_text
    rows = [values(line) for line in array_body(text, "image_info").splitlines() if "{" in line]
    full_screen = {row[0]: row for row in rows if row[1:5] == [0, 0, 320, 172] and row[5] > 0}
    backgrounds = dict(values(line) for line in array_body(text, "ui_page_backgrounds", True).splitlines()
                       if "{" in line)
    if slots is None:
        if re.search(r"\bui_editor_managed_slots\[\]", text):
            managed = values(array_body(text, "ui_editor_managed_slots"))
            slots = [page for page in managed if page in full_screen]
        else:
            slots = [0x401]
    elif isinstance(slots, int):
        slots = [slots]
    if not slots:
        raise ValueError("No full-screen 320x172 pages were selected from the export")
    if len(set(slots)) != len(slots) or any(slot <= 0 or slot >= 0xffffffff for slot in slots):
        raise ValueError("Page resource IDs must be unique and valid")

    table = values(array_body(text, "image_used_list"))
    pages, references = [], []
    for slot in slots:
        row = full_screen.get(backgrounds.get(slot, slot))
        if row is None:
            raise ValueError(f"Expected a nonempty 320x172 picture slot at {slot:#x}")
        refs = frame_references(row, table)
        pages.append((slot, len(references), len(refs)))
        references.extend(refs)
    q55_widgets = {}
    selected_pages = set(slots)
    rows_by_id = {row[0]: row for row in rows}
    for line in array_body(text, "ui_overlays", True).splitlines():
        if "{" not in line:
            continue
        owner, key = values(line)
        if owner not in selected_pages:
            continue
        row = rows_by_id[key]
        if row[7] not in (Q55_OVERLAY_PLAY_MODE, STREAM_OVERLAY_PLAY_MODE):
            continue
        if row[1:5] != [0, 0, 320, 172]:
            raise ValueError(f"Compressed widget {key:#x} must cover the screen at (0, 0)")
        refs = frame_references(row, table)
        if len(references) + len(refs) > 65535:
            raise ValueError("全屏动画控件的压缩帧索引超出 SDK 上限。")
        kind = "DISPLAY_WIDGET_Q55" if row[7] == Q55_OVERLAY_PLAY_MODE else "DISPLAY_WIDGET_STREAM"
        q55_widgets[key] = (len(references), len(refs), kind)
        references.extend(refs)
    indices = values(array_body(text, "image_search_info"))
    pixels = bytes.fromhex(re.sub(r"0[xX]|,", "", array_body(data_text, "all_image_data")))
    markers = sorted(((int(offset), codec) for codec, offset in re.findall(
        r"^#define\s+UI_(HUFF565|FAST565|DEFLATE|JPEG_Q70|JPEG_Q55_444|JPEG_Q55|INDEXED256|INDEXED128)"
        r"_DATA_START\s+(\d+)u?\s*$", text, re.M)),
        reverse=True)
    formats = set()
    unique = {}
    frames = []
    packed = bytearray()
    for index in references:
        if index < 0 or (index + 1) * 4 > len(indices):
            raise ValueError(f"Invalid frame index: {index}")
        if index not in unique:
            offset, alpha, dimensions, flags = indices[index * 4:index * 4 + 4]
            size = flags & 0xffffff
            if (alpha or dimensions != ((320 << 16) | 172) or flags >> 24 != 1
                    or offset < 0 or size == 0 or offset + size > len(pixels)):
                raise ValueError(f"Frame {index} must be an opaque RGB565 image")
            codec = next((codec for marker, codec in markers if offset >= marker), "JLP_RLE")
            for name, magic in (("HUFF565", b"H565"), ("FAST565", b"F565")):
                if name == codec and pixels[offset:offset + 4] != magic:
                    raise ValueError(f"Frame {index} signature does not match {name}")
            frame = pixels[offset:offset + size]
            if frame.startswith(b"J444") and codec != "JPEG_Q55_444":
                raise ValueError(f"J444 frame {index} requires the UI_JPEG_Q55_444_DATA_START marker")
            if codec in JPEG_EXPORTS:
                check_jpeg_frame(frame, index, enhanced=codec == "JPEG_Q55_444")
            elif codec in INDEXED_EXPORTS:
                check_indexed_frame(frame, index, INDEXED_EXPORTS[codec])
            if codec == "JLP_RLE":
                frame = jlp_to_deflate(frame)
                codec = "DEFLATE"
            formats.add(codec)
            if codec in ("HUFF565", "FAST565") or codec in JPEG_EXPORTS or codec in INDEXED_EXPORTS:
                packed.extend(bytes(-len(packed) % 4))
            unique[index] = (len(packed), len(frame))
            packed.extend(frame)
        frames.append(unique[index])
    if len(formats) != 1:
        raise ValueError("Select full-screen pages exported with the same codec")
    codec = formats.pop()
    if any(kind == "DISPLAY_WIDGET_Q55" for _, _, kind in q55_widgets.values()) and codec != "JPEG_Q55":
        raise ValueError("Q55 全屏动画控件要求资源包使用 JPG Q55。")
    codebook = (source / "huff565_codebook.h").read_bytes() if codec == "HUFF565" else None
    stream_start = markers[-1][0] if markers else len(pixels)
    settings, actions = page_settings(source, pages)
    widgets, images, spans, widget_data = import_widgets(text, rows, pages, table, indices, pixels,
                                                        stream_start, actions, q55_widgets)
    selected_ids = set(slots) | {widget[0] for widget in widgets}
    selected_ids.update(backgrounds[slot] for slot in slots if slot in backgrounds)
    resource_ids = imported_resource_ids(id_text, selected_ids)
    output = output / (JPEG_EXPORTS[codec][1] if codec in JPEG_EXPORTS else codec.lower())
    output.mkdir(parents=True, exist_ok=True)
    (output / "pictures.bin").write_bytes(packed)
    (output / "widgets.bin").write_bytes(widget_data)
    if codebook is not None:
        (output / "huff565_codebook.h").write_bytes(codebook)
    write_index(output, codec, frames, pages, len(packed), widgets, images, spans, len(widget_data),
                settings, resource_ids)
    report(f"{codec}: {len(frames)} frames, {len(unique)} unique, {len(packed)} bytes")
    report("Pages: " + ", ".join(f"{page:#010x} ({count} frames)" for page, _, count in pages))
    report(f"Widgets: {len(widgets)}, {len(widget_data)} bytes")
    report(f"SHA-256: {hashlib.sha256(packed).hexdigest()}")
    return output


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="directory containing all_image_data.h")
    parser.add_argument("--slot", action="append", type=lambda value: int(value, 0),
                        help="page ID to import; repeat to select multiple pages")
    args = parser.parse_args()
    sdk = Path(__file__).resolve().parent.parent
    import_clip(args.source, sdk / "app/src/display/resources", args.slot)
