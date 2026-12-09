"""Host-check the actual JPEG renderer, LCD window commands, DMA lifetime and widgets."""
import argparse
import ctypes
import hashlib
import json
from pathlib import Path
import subprocess
import sys

from PIL import Image
import build_display_codec_compare as base


HARNESS = r'''
#include "display.c"
static unsigned char screen[320*172*2], visits[320*172], saved[UI_JPEG_LCD_PIXELS * 2];
static unsigned char *pending;
static unsigned pending_size, x0, x1, y0, y1, dc, command, argn, errors;
static unsigned char args[4];
static unsigned command_bytes, dma_submissions;
int display_port_open(void) { return 0; }
void display_port_select(int active) { (void)active; }
void display_port_data(int value) { dc=value; }
int display_port_reset(int value) { (void)value; return 0; }
void display_port_backlight(int value) { (void)value; }
int display_port_write(uint8_t value) {
    ++command_bytes;
    if (pending) ++errors;
    if (!dc) { command=value; argn=0; }
    else if (command==0x2a || command==0x2b) {
        if (argn>=4) { ++errors; return -1; }
        args[argn++]=value;
        if (argn==4) {
            unsigned a=args[0]*256+args[1], b=args[2]*256+args[3];
            if (command==0x2a) { x0=a; x1=b; }
            else { y0=a; y1=b; }
        }
    }
    return 0;
}
int display_port_dma_wait(void) {
    if (pending) {
        if (memcmp(saved,pending,pending_size)) ++errors;
        unsigned width=x1-x0+1, height=y1-y0+1;
        if (x1>=320 || y0<34 || y1>=206 || pending_size!=width*height*2) {
            ++errors; pending=NULL; return -1;
        }
        for (unsigned y=0;y<height;++y) for(unsigned x=0;x<width;++x) {
            unsigned i=(y0-34+y)*320+x0+x, j=(y*width+x)*2;
            screen[i*2]=pending[j]; screen[i*2+1]=pending[j+1];
            if (++visits[i]!=1) ++errors;
        }
        pending=NULL;
    }
    return errors ? -1 : 0;
}
int display_port_dma_submit(uint8_t *data,unsigned size) {
    if (pending || size>sizeof(saved)) { ++errors; return -1; }
    ++dma_submissions;
    pending=data; pending_size=size; memcpy(saved,data,size); return 0;
}
void display_port_delay_ms(unsigned ms) { (void)ms; }
uint32_t display_port_ticks(void) { return 0; }
uint32_t display_port_ticks_2ms(void) { return 0; }
void display_port_report_timing(unsigned a,unsigned b) { (void)a; (void)b; }
void display_port_watchdog(void) {}
void display_port_profile(enum display_profile p,int high) { (void)p; (void)high; }
void display_port_error(const char *s) { (void)s; }

static const struct display_page *test_widget_page(void) {
    const struct display_page *page=ad1x_display_find_page(DISPLAY_PAGE_MAIN);
    return page ? page : ad1x_display_start_page();
}

unsigned test_layout(unsigned *info) {
    const struct display_page *page=test_widget_page();
    if (!page) return 0;
    info[0]=page->first_frame;
    info[1]=page->first_widget;
    info[2]=page->widget_count;
    return PICTURE_COUNT;
}

static int render_frame(unsigned frame,int widgets,unsigned value,int move,int keep_screen) {
    unsigned refresh_height = DISPLAY_HEIGHT;
    if (!keep_screen) {
        memset(screen,0,sizeof(screen));
#ifdef DISPLAY_ASSET_STATIC_FOOTER_Y
        footer_on_screen = 0;
#endif
    }
#ifdef DISPLAY_ASSET_STATIC_FOOTER_Y
    if (widgets && footer_on_screen) {
        refresh_height = DISPLAY_ASSET_STATIC_FOOTER_Y;
    }
#endif
    memset(visits,0,sizeof(visits));
    pending=NULL; errors=0; command_bytes=0; dma_submissions=0;
    const struct display_page *page=test_widget_page();
    struct display_widget_state state[DISPLAY_MAX_WIDGETS];
    for (unsigned i=0;i<page->widget_count;++i) {
        const struct display_widget *w=ad1x_display_widgets(page)+i;
        state[i].value=w->type==DISPLAY_WIDGET_NUMBER ? value : w->initial;
        state[i].x=w->x; state[i].y=w->y;
        state[i].hidden=widgets==2 || w->initial_hidden;
        if(move && i==0) { state[i].x=315; state[i].y=168; }
    }
    int result=widgets ? ad1x_display_draw_page(page,frame,state) : ad1x_display_draw_frame(frame);
    if (result || errors || pending) return -1;
    for(unsigned i=0;i<320*172;++i) if(visits[i] != (i < 320 * refresh_height)) return -2;
    return 0;
}
int test_render(unsigned frame,int widgets,unsigned value,int move) {
    return render_frame(frame,widgets,value,move,0);
}
int test_keep_screen(unsigned frame,int widgets,unsigned value) {
    return render_frame(frame,widgets,value,0,1);
}
const unsigned char *test_screen(void) { return screen; }
unsigned test_command_bytes(void) { return command_bytes; }
unsigned test_dma_submissions(void) { return dma_submissions; }
'''


def overlay(background, widgets, images, blob, value, move):
    out = bytearray(background)
    for i, w in enumerate(widgets):
        _, _, _, initial, first_image, _, x, y, width, height, _, kind, digits, leading, _, hidden = w
        if hidden:
            continue
        if move and i == 0:
            x, y = 315, 168
        glyphs = [(x, initial)]
        if kind == 'DISPLAY_WIDGET_NUMBER':
            glyphs, current = [], value
            for digit in range(int(digits), 0, -1):
                glyph = current % 10 if current or digit == int(digits) or int(leading) else 10
                glyphs.append((x + (digit - 1) * width, glyph))
                current //= 10
        for gx, glyph in glyphs:
            rgb, alpha = images[first_image + glyph]
            for dy in range(height):
                for dx in range(width):
                    px, py = gx + dx, y + dy
                    if not (0 <= px < 320 and 0 <= py < 172):
                        continue
                    src, dest = dy * width + dx, (py * 320 + px) * 2
                    a = 255 if alpha == 0xffffffff else blob[alpha + src]
                    fg = int.from_bytes(blob[rgb+src*2:rgb+src*2+2], 'big')
                    bg = int.from_bytes(out[dest:dest+2], 'big')
                    channels = [((a*f+(255-a)*b+127)//255) for f, b in
                                zip((fg>>11, (fg>>5)&63, fg&31),
                                    (bg>>11, (bg>>5)&63, bg&31))]
                    pixel = channels[0]<<11 | channels[1]<<5 | channels[2]
                    out[dest:dest+2] = pixel.to_bytes(2, 'big')
    return bytes(out)


def main():
    import re
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--quality', type=int, choices=(35, 55, 70), default=70)
    parser.add_argument('--lcd-mcus', type=int, choices=(1, 2), default=1)
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    resources = base.RESOURCES / ('jpeg' if args.quality == 70 else f'jpeg_q{args.quality}')
    index = (resources / 'picture_index.h').read_text(encoding='utf-8')
    widget_section = index.split('display_widgets[] = {')[1].split('};')[0]
    widgets = []
    for row in re.findall(r'\{([^}]+)\}', widget_section):
        widgets.append([int(v.strip()) if v.strip().isdigit() else v.strip() for v in row.split(',')])
    image_section = index.split('display_widget_images[] = {')[1].split('};')[0]
    images = [tuple(map(int, pair)) for pair in re.findall(r'\{(\d+)u, (\d+)u\}', image_section)]
    blob = (resources / 'widgets.bin').read_bytes()
    footer_y = re.search(r'^#define DISPLAY_ASSET_STATIC_FOOTER_Y (\d+)', index, re.M)
    if footer_y:
        footer_start = int(footer_y[1]) * 320 * 2
        footer_offset = int(re.search(r'^#define DISPLAY_ASSET_STATIC_FOOTER_OFFSET (\d+)', index, re.M)[1])
        footer = blob[footer_offset:footer_offset + 320*172*2 - footer_start]

    def add_footer(screen):
        if footer_y:
            return screen[:footer_start] + footer
        return screen

    section = '.rdata,"dr"' if sys.platform == 'win32' else '.rodata,"a"'
    with base.decoder_workspace() as stage:
        harness = stage / 'verify.c'
        harness.write_text(HARNESS, encoding='ascii')
        asm = stage / 'assets.S'
        text = f'.section {section}\n'
        for symbol, name in [('ad1x_picture_data', 'pictures.bin'), ('ad1x_widget_data', 'widgets.bin')]:
            text += (f'.balign 4\n.globl {symbol}\n{symbol}:\n.incbin "{(resources/name).as_posix()}"\n'
                     f'.globl {symbol}_end\n{symbol}_end:\n')
        asm.write_text(text, encoding='ascii')
        dll = stage / ('render.dll' if sys.platform == 'win32' else 'render.so')
        subprocess.run(['gcc', '-O2', '-Wall', '-Wextra', '-Werror', '-shared',
                        '-DAD1X_DISPLAY_ONLY=1', '-DAD1X_DISPLAY_USE_JPEG=1',
                        '-DAD1X_DISPLAY_JPEG_IDCT_ASM=0',
                        f'-DAD1X_DISPLAY_JPEG_LCD_MCUS={args.lcd_mcus}',
                        f'-DAD1X_DISPLAY_JPEG_QUALITY={args.quality}',
                        '-I', str(base.DISPLAY), '-I', str(base.CODEC_INCLUDE), str(harness), str(asm),
                        str(base.DISPLAY/'gc9307.c'), str(base.CODEC/'ui_jpeg.c'),
                        str(base.CODEC/'tjpgd/tjpgd.c'), '-o', str(dll)], check=True)
        library = ctypes.CDLL(str(dll))
        frame_hash = hashlib.sha256()
        transfers = 220 // args.lcd_mcus
        command_bytes = transfers * 6 + 11 * 5
        try:
            library.test_screen.restype = ctypes.POINTER(ctypes.c_ubyte)
            library.test_layout.argtypes = [ctypes.POINTER(ctypes.c_uint)]
            library.test_layout.restype = ctypes.c_uint
            layout = (ctypes.c_uint * 3)()
            frame_count = library.test_layout(layout)
            if not frame_count:
                raise ValueError('No valid JPEG pages')
            background_frame, first_widget, count = layout
            widgets = widgets[first_widget:first_widget+count]
            first_screen = None
            next_screen = None
            for frame in range(frame_count):
                if library.test_render(frame, 0, 0, 0):
                    raise ValueError(f'LCD/DMA error on frame {frame}')
                if library.test_command_bytes() != command_bytes or library.test_dma_submissions() != transfers:
                    raise ValueError('Unexpected LCD window commands or DMA submission count')
                screen = ctypes.string_at(library.test_screen(), 320*172*2)
                frame_hash.update(screen)
                if frame == background_frame:
                    first_screen = screen
                if frame == background_frame + 1:
                    next_screen = screen
            for value in (0, 8, 42, 100):
                for move in (0, 1):
                    if library.test_render(0, 1, value, move):
                        raise ValueError('Widget rendering or DMA error')
                    actual = ctypes.string_at(library.test_screen(), 320*172*2)
                    expected = add_footer(overlay(first_screen, widgets, images, blob, value, move))
                    if actual != expected:
                        raise ValueError(f'Widget composition mismatch: value={value}, move={move}')
                    if value == 42 and not move and args.lcd_mcus == 1 and args.output is None:
                        base.as_image(actual).save(resources/'preview_with_widgets.png')
            if library.test_render(0, 2, 42, 0) or ctypes.string_at(library.test_screen(), 320*172*2) != add_footer(first_screen):
                raise ValueError('Hidden widgets changed the background')
            if footer_y:
                if library.test_keep_screen(1, 1, 42):
                    raise ValueError('Second frame rewrote the static footer or left gaps')
                repeat_transfers = library.test_dma_submissions()
                expected = add_footer(overlay(next_screen, widgets, images, blob, 42, 0))
                if ctypes.string_at(library.test_screen(), 320*172*2) != expected:
                    raise ValueError('Second frame did not preserve the static footer')
                if (library.test_keep_screen(background_frame, 0, 0) or
                        ctypes.string_at(library.test_screen(), 320*172*2) != first_screen or
                        library.test_keep_screen(0, 2, 42) or
                        ctypes.string_at(library.test_screen(), 320*172*2) != add_footer(first_screen)):
                    raise ValueError('Direct full-frame rendering failed to invalidate the footer')
        finally:
            if sys.platform == 'win32':
                import _ctypes
                _ctypes.FreeLibrary(library._handle)
    report = dict(rendered_playback_frames=frame_count, checked_pixels_per_frame=320*172,
                  window_offset_y=34, lcd_mcus_per_transfer=args.lcd_mcus,
                  lcd_dma_submissions_per_frame=transfers, lcd_command_bytes_per_frame=command_bytes,
                  rendered_rgb565_sha256=frame_hash.hexdigest(), dma_buffer_lifetime='passed',
                  widget_alpha_and_digits='passed', hidden_widgets='passed',
                  widget_screen_edge_clipping='passed', on_board_test=False,
                  picture_sha256=hashlib.sha256((resources/'pictures.bin').read_bytes()).hexdigest(),
                  widget_sha256=hashlib.sha256(blob).hexdigest())
    if footer_y:
        report.update(static_footer_y=int(footer_y[1]), static_footer_persistence='passed',
                      repeat_frame_dma_submissions=repeat_transfers)
    name = 'render_verification.json' if args.lcd_mcus == 1 else f'render_verification_lcd{args.lcd_mcus}.json'
    (args.output or resources / name).write_text(json.dumps(report, indent=2)+'\n', encoding='ascii')
    print(json.dumps(report, indent=2))


if __name__ == '__main__':
    main()
