"""Offline integrity check for experimental CR10 files. No pixel decoding."""
from pathlib import Path
import struct
def check(data):
    if len(data)!=1164848:raise ValueError('unexpected length')
    magic,version,w,h,extra,pitch,sequence,n=struct.unpack_from('<4s7I',data)
    if (magic,version,w,h,extra,pitch,n)!=(b'CR10',1,1280,720,8,1600,1164800) or not sequence:
        raise ValueError('unexpected header')
    tag,stored,seq2,n2=struct.unpack_from('<4s3I',data,32+n)
    if (tag,seq2,n2)!=(b'END!',sequence,n):raise ValueError('footer mismatch')
    pixels=memoryview(data)[32:32+n]
    checksum=2166136261
    for value in pixels:checksum=((checksum^value)*16777619)&0xffffffff
    if checksum!=stored:raise ValueError('payload checksum mismatch')
    return sequence,pixels
if __name__=='__main__':
    import sys
    for p in sys.argv[1:]:
        seq,pixels=check(Path(p).read_bytes())
        print(p,seq,len(pixels),'bytes verified')
