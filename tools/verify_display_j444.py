"""Verify the V191 J444 adapter, DMA buffer ordering and all packed frames on PC."""
import argparse
import ctypes as ct
from pathlib import Path
import re
import subprocess
import sys
import numpy as np
from PIL import Image

SDK = Path(__file__).resolve().parents[1]
ROOT = SDK.parents[3]
sys.path.insert(0, str(ROOT / "UI_EXE/Code"))
import jpeg444

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("pack", type=Path)
    ap.add_argument("scratch", type=Path)
    ap.add_argument("--low-ram",action="store_true",help="Test arithmetic clip and original chroma paths")
    a=ap.parse_args()
    a.scratch.mkdir(parents=True,exist_ok=True)
    display=SDK/"app/src/display"
    dll=a.scratch/("verify_j444.dll" if sys.platform=="win32" else "verify_j444.so")
    options=["-DAD1X_DISPLAY_JPEG_CLIP_LUT=0","-DAD1X_DISPLAY_JPEG_SINGLE_CHROMA=0","-DAD1X_DISPLAY_JPEG_PACKED_CLIP=0","-DAD1X_DISPLAY_JPEG_PAIR_WRITE=0"] if a.low_ram else []
    subprocess.run(["gcc","-shared","-O2","-std=c11","-Wall","-Wextra",
                    "-DCPU_SH55=1","-DD_APP_TOY=1","-DCATUI_J444_TEST_STATS=1",*options,
                    "-DXW_UI_LIB_BUILD=1","-DAD1X_DISPLAY_USE_JPEG=1",
                    "-I",str(ROOT/"AD1X_UI/ui_lib/include"),"-I",str(ROOT/"AD1X_UI/ui_lib/src"),
                    "-I",str(display),
                    str(ROOT/"AD1X_UI/ui_lib/src/jpeg444_draw.c"),"-o",str(dll)],check=True)
    lib=ct.CDLL(str(dll))
    callback=ct.CFUNCTYPE(ct.c_int,ct.c_void_p,ct.c_void_p,*([ct.c_uint]*4))
    draw=lib.ui_jpeg444_draw_lcd
    draw.argtypes=[ct.c_char_p,ct.c_size_t,ct.c_void_p,callback,ct.c_void_p]
    draw.restype=ct.c_int
    stats=lib.ui_jpeg444_test_dc_count
    stats.argtypes=[ct.c_uint]
    stats.restype=ct.c_uint32
    clip=lib.ui_jpeg444_test_clip
    clip.argtypes=[ct.c_int32]
    clip.restype=ct.c_uint
    for v in (*range(-2048,2048),-2147483648,2147483647):
        u=v&1023
        assert clip(v)==(u if u<256 else 255 if u<512 else 0)
    print(f"PASS exact clip table/arithmetic; low_ram={a.low_ram}",flush=True)
    wire=lib.ui_jpeg444_test_wire
    wire.argtypes=[ct.c_int,ct.c_int,ct.c_int]
    wire.restype=ct.c_uint16
    def reference_wire(r,g,b):
        r,g,b=(clip(v) for v in (r,g,b))
        return (r&248)|(g>>5)|((g&28)<<11)|((b&248)<<5)
    # Vary every 10-bit residue independently, and test mixed signs/clamps.
    for v in range(-2048,2048):
        for rgb in ((v,0,0),(0,v,0),(0,0,v),(v,v,v),(v,-v,v+513)):
            assert wire(*rgb)==reference_wire(*rgb)
    rng=np.random.default_rng(20261229)
    for rgb in rng.integers(-65536,65536,(100000,3)).tolist():
        assert wire(*rgb)==reference_wire(*rgb)
    counts_wire=lib.ui_jpeg444_test_wire_count
    counts_wire.argtypes=[ct.c_uint]
    counts_wire.restype=ct.c_uint32
    wire_before=[counts_wire(k) for k in (0,1)]
    print("PASS packed RGB565 clipping and wire layout",flush=True)

    buffers=(ct.c_uint32*512)() # 2 * 64 * 8 * 2 B
    addresses=[ct.addressof(buffers),ct.addressof(buffers)+1024]
    def verify(blob, expected):
        result=np.empty((172,320),dtype=">u2")
        pending=None
        errors=[]
        count=0
        @callback
        def receive(_,ptr,x,y,w,h):
            nonlocal pending,count
            try:
                assert (x,y,w,h)==(count%5*64,count//5*8,64,min(8,172-count//5*8))
                assert ptr==addresses[count%2]
                if pending:
                    p,old=pending
                    assert ct.string_at(p,len(old))==old, "DMA buffer overwritten"
                data=ct.string_at(ptr,w*h*2)
                pending=ptr,data
                result[y:y+h,x:x+w]=np.frombuffer(data,dtype=">u2").reshape(h,w)
                count+=1
                return 1
            except Exception as exc:
                errors.append(repr(exc));return 0
        rc=draw(blob,len(blob),buffers,receive,None)
        assert rc==0 and count==110 and not errors,(rc,count,errors)
        assert np.array_equal(result,expected), "Pixel mismatch"
    t=(a.pack/"picture_index.h").read_text(encoding="utf8")
    refs=[tuple(map(int,x)) for x in re.findall(r"\{(\d+)u, (\d+)u\}",t.split("display_pictures[] = {")[1].split("};")[0])]
    raw=(a.pack/"pictures.bin").read_bytes()
    for i,(o,n) in enumerate(dict.fromkeys(refs),1):
        assert o%4==0 and o+n<=len(raw)
        blob=raw[o:o+n]
        expected=jpeg444.decode_resource(blob,(172,320))
        verify(blob,expected)
    counts=[stats(k) for k in range(8)]
    assert sum(counts)==len(set(refs))*880
    print(f"Full-frame MCU masks (Y/Cb/Cr DC-only): {counts}; both chroma DC-only {(counts[6]+counts[7])/sum(counts):.2%}",flush=True)
    wire_stats=[counts_wire(k)-wire_before[k] for k in (0,1)]
    if sum(wire_stats):
        print(f"Wire conversion valid-range/clipped: {wire_stats}, fast {wire_stats[0]/sum(wire_stats):.2%}",flush=True)
    solid=Image.new("RGB",(320,172),(90,167,241))
    blob=jpeg444.encode(solid)
    assert blob[4]==1
    verify(blob,jpeg444.rgb565(np.asarray(solid)))
    # Independent gray gradient and high-frequency colorful patterns exercise
    # constant-chroma and general 4:4:4, including the last four rows.
    for pixels in (np.repeat(np.tile(np.arange(320,dtype=np.uint16)%256,(172,1))[:,:,None],3,axis=2).astype(np.uint8),
                   np.random.default_rng(444).integers(0,256,(172,320,3),dtype=np.uint8)):
        blob2=jpeg444.encode(Image.fromarray(pixels))
        verify(blob2,jpeg444.decode_resource(blob2,(172,320)))
    @callback
    def abort(*_):return 0
    for bad in (b"", b"J444", blob[:16], b"X"+blob[1:], blob[:-2],blob):
        assert draw(bad,len(bad),buffers,abort,None)!=0
    print(f"PASS {len(refs)} slots / {i} unique J444 frames; exact RGB565, 110 full DMA tiles, PAL8, rejection and abort")
    if sys.platform=="win32":
        import _ctypes
        _ctypes.FreeLibrary(lib._handle)

if __name__=="__main__":
    main()
