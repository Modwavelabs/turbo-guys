#!/usr/bin/env python3
"""Recover original public SDK packaging blobs from a previously built package.
Only write byte-for-byte matches to the pinned upstream hashes."""
from pathlib import Path
import sys,struct,hashlib
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"base/tools"))
import fm1pkg_make as m
from fm1_install import logical_image
raw=logical_image(Path(sys.argv[1]).read_bytes())
e=bytearray(raw[0x40:0x90]);m.enc(e,0,len(e))
_,_,crc,_,off,size,_=struct.unpack_from('<HHHHIII',e)
f=bytearray(raw[off:off+size])
assert m.crc16(f)==crc
def entry(data,off):
    e=bytearray(data[off:off+32]); assert m.crc16(e[2:])==struct.unpack_from('<H',e)[0]
    return struct.unpack_from('<HHIIBBH16s',e)
s=bytearray(f[32:64]);m.enc(s,0,32)
_,c,o,n,*_=entry(s,0); spl=f[o:o+n];assert m.crc16(spl)==c
a=f[0x4000:];m.sfc(a,0,len(a),0,m.KEY)
_,_,_,blk,*_=entry(a,0)
_,c,o,n,*_=entry(a,64); cfg=a[o:o+n];assert m.crc16(cfg)==c
_,c,o,n,*_=entry(a,blk+32);eq=a[blk+o:blk+o+n];assert m.crc16(eq)==c
root=Path.home()/'fw-AC79_AIoT_SDK/cpu/wl82/tools'
for name,b,sha in [('uboot.boot',spl,'4e3b4c220dc96641cb5a723f41e68ce41d5261ae9434bb33fbd7f2c59976ded4'),('cfg_tool.bin',cfg,'276579954f076886a6a7694f65dc71c034a63a2c204b76749065c0ac7b010d1b'),('cfg/eq_cfg_hw.bin',eq,'41167491bffed4651750719c973d2758adeb9021a5670d02d6a53c85ed80ea7d')]:
    assert hashlib.sha256(b).hexdigest()==sha
    p=root/name;p.parent.mkdir(parents=True,exist_ok=True);p.write_bytes(b);print(name,len(b),'pinned hash OK')
