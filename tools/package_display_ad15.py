"""Prepare a downloadable AD15 voice_toy display package from the linked ELF."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import struct


def elf_tables(path):
    elf = path.read_bytes()
    if elf[:6] != b"\x7fELF\x01\x01":
        raise ValueError("Expected a little-endian 32-bit AD15 ELF")
    start, = struct.unpack_from("<I", elf, 32)
    stride, count, names_index = struct.unpack_from("<HHH", elf, 46)
    sections = [struct.unpack_from("<10I", elf, start + i * stride) for i in range(count)]

    def payload(section):
        offset, size = section[4:6]
        return elf[offset:offset + size]

    def name(strings, index):
        return strings[index:strings.index(b"\0", index)].decode()

    section_names = payload(sections[names_index])
    named = {name(section_names, section[0]): section for section in sections}
    symtab = named[".symtab"]
    strings = payload(sections[symtab[6]])
    symbols = {}
    for offset in range(symtab[4], symtab[4] + symtab[5], symtab[9]):
        index, address, size, _, _, section = struct.unpack_from("<IIIBBH", elf, offset)
        symbols[name(strings, index)] = (address, size, section)
    address, size, index = symbols["ad1x_picture_data"]
    section = sections[index]
    offset = section[4] + address - section[3]
    return named, payload, symbols, elf[offset:offset + size]


def main():
    sdk = Path(__file__).resolve().parent.parent
    build = sdk / "app/post_build/sh55"
    voice_toy = build / "voice_toy"
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--elf", type=Path, default=build / "sdk.elf")
    parser.add_argument("--output", type=Path, default=voice_toy / "display_firmware")
    args = parser.parse_args()
    named, payload, symbols, linked_pictures = elf_tables(args.elf)
    codec = {1: "HUFF565", 2: "FAST565", 3: "DEFLATE", 4: "PREDICT565", 5: "WEBP", 6: "JPEG"}[
        symbols["ad1x_picture_codec"][0]
    ]
    resource_name = codec.lower()
    if codec == "JPEG":
        quality = symbols.get("ad1x_jpeg_quality", (70, 0, 0))[0]
        if quality not in (35, 55, 70):
            raise ValueError(f"Unsupported JPEG quality in ELF: {quality}")
        if quality != 70:
            resource_name = f"jpeg_q{quality}"
    resources = sdk / "app/src/display/resources" / resource_name
    if linked_pictures != (resources / "pictures.bin").read_bytes():
        raise ValueError("The ELF picture data differs from the current resources. Rebuild voice_toy.")
    if codec == "JPEG":
        lcd_mcus = symbols.get("ad1x_jpeg_lcd_mcus", (1, 0, 0))[0]
        if lcd_mcus not in (1, 2):
            raise ValueError(f"Unsupported JPEG LCD group size in ELF: {lcd_mcus}")
        buffer_bytes = 1024 * lcd_mcus
    else:
        buffer_bytes = 5760 if codec in ("DEFLATE", "PREDICT565") else 5120
    if symbols["line_buffer"][1] != buffer_bytes or named[".app_code"][3] != 0x100100:
        raise ValueError("Unexpected AD15 display buffer or application address")
    picture_offset = symbols["ad1x_picture_data"][0] - named[".app_code"][3]
    if picture_offset != 0xF00:
        raise ValueError("The ELF does not use the fixed AD15 picture offset. Rebuild voice_toy.")

    # This is the section order used by the public SDK's SH55 download script.
    app = b"".join(payload(named[name]) for name in
                   (".app_code", ".data", ".debug_data", ".lowpower_overlay") if name in named)
    output = args.output
    output.mkdir(parents=True, exist_ok=True)
    (output / "app.bin").write_bytes(app)
    for name in ("isd_download.exe", "isd_config.ini", "sh55loader.uart", "uboot.boot", "dir_eng"):
        shutil.copy2(voice_toy / name, output / name)
    (output / "download.cmd").write_bytes(
        b'@echo off\r\nsetlocal\r\ncd /d "%~dp0"\r\n'
        b'isd_download.exe -tonorflash -dev sh55 -boot 0x0 -div8 -wait 100 '
        b'-uboot uboot.boot -uboot_compress -app app.bin -res dir_eng\r\n'
        b'if errorlevel 1 (echo Download failed. & pause & exit /b 1)\r\npause\r\n')
    report = {
        "chip": "AD15N",
        "codec": codec,
        "app_bytes": len(app),
        "app_sha256": hashlib.sha256(app).hexdigest(),
        "picture_bytes": len(linked_pictures),
        "picture_offset_in_app": f"0x{picture_offset:X}",
        "picture_sha256": hashlib.sha256(linked_pictures).hexdigest(),
        "lcd_buffer_bytes": symbols["line_buffer"][1],
        "static_ram_bytes": named[".heap_buf"][3] - named[".data"][3],
        "heap_bytes": named[".heap_buf"][5] + 1,
    }
    if codec == "JPEG":
        report["jpeg_quality"] = quality
        report["jpeg_lcd_mcus_per_transfer"] = lcd_mcus
        # Editor imports contain new assets, without the demo's host test reports.
        verification_path = resources / "verification.json"
        if verification_path.is_file():
            verified = json.loads(verification_path.read_text(encoding="ascii"))
            if verified["picture_sha256"] != report["picture_sha256"] or verified["quality"] != quality:
                raise ValueError("JPEG verification does not match the linked pictures")
            report["jpeg"] = verified
        render_path = resources / ("render_verification.json" if lcd_mcus == 1
                                   else f"render_verification_lcd{lcd_mcus}.json")
        if render_path.is_file():
            render = json.loads(render_path.read_text(encoding="ascii"))
            if (render["picture_sha256"] != report["picture_sha256"] or
                    render["widget_sha256"] != hashlib.sha256((resources / "widgets.bin").read_bytes()).hexdigest()):
                raise ValueError("JPEG renderer verification does not match the resources")
            report["renderer_verification"] = render
    (output / "package.json").write_text(json.dumps(report, indent=2) + "\n", encoding="ascii")
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
