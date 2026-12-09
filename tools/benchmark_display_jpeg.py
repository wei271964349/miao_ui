"""Measure decoder-only host time; this does not predict AD15 frame rate."""
import argparse
import ctypes
import json
import re
from statistics import median
import subprocess
import sys
from time import perf_counter

import build_display_codec_compare as base


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', required=True, type=base.Path)
    args = parser.parse_args()
    resources = base.RESOURCES/'jpeg'
    section = (resources/'picture_index.h').read_text().split('display_pictures[] = {')[1].split('};')[0]
    references = list(dict.fromkeys((int(a), int(b)) for a, b in re.findall(r'\{(\d+)u, (\d+)u\}', section)))
    pictures = (resources/'pictures.bin').read_bytes()
    with base.decoder_workspace() as stage:
        wrapper = stage/'benchmark.c'
        wrapper.write_text('''#include "ui_lib.h"
static int discard(void *ctx, const uint16_t *pixels, unsigned x, unsigned y, unsigned w, unsigned h)
{ (void)ctx; (void)pixels; (void)x; (void)y; (void)w; (void)h; return 1; }
int bench_decode(const uint8_t *data, size_t size, unsigned repeats)
{ while(repeats--) { int result=ui_jpeg_draw(data,size,discard,0); if(result) return result; } return 0; }
''', encoding='ascii')
        binary = stage/('bench.dll' if sys.platform=='win32' else 'bench.so')
        subprocess.run(['gcc','-O2','-Wall','-Wextra','-Werror','-shared',
                        '-DAD1X_DISPLAY_ONLY=1','-DAD1X_DISPLAY_USE_JPEG=1',
                        '-DAD1X_DISPLAY_JPEG_IDCT_ASM=0',
                        '-I',str(base.DISPLAY), '-I', str(base.CODEC_INCLUDE),str(wrapper),str(base.CODEC/'ui_jpeg.c'),
                        str(base.CODEC/'tjpgd/tjpgd.c'),'-o',str(binary)],check=True)
        lib=ctypes.CDLL(str(binary))
        try:
            lib.bench_decode.argtypes=[ctypes.c_char_p,ctypes.c_size_t,ctypes.c_uint]
            streams=[pictures[o:o+s] for o,s in references]
            elapsed=[]
            for run in range(4):
                start=perf_counter()
                for stream in streams:
                    if lib.bench_decode(stream,len(stream),5): raise ValueError('Decoder error')
                if run: elapsed.append(perf_counter()-start)
        finally:
            if sys.platform=='win32':
                import _ctypes
                _ctypes.FreeLibrary(lib._handle)
    report={'host_only':True,'unique_frames':len(streams),'repeats_per_frame':5,
            'seconds_per_run':elapsed,'median_seconds':median(elapsed),
            'milliseconds_per_frame':median(elapsed)*1000/(len(streams)*5)}
    args.output.parent.mkdir(parents=True,exist_ok=True)
    args.output.write_text(json.dumps(report,indent=2)+'\n',encoding='ascii')
    print(json.dumps(report,indent=2))


if __name__=='__main__': main()
