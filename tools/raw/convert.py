"""Experimental v008 R10 to uncompressed CFA DNG. No third-party dependencies."""
import argparse,struct,sys,os
from array import array
from pathlib import Path
from verify_pair import check
W,H=1280,720
def unpack(raw,layout):
    if len(raw)!=W*H*5//4:raise ValueError('wrong active byte count')
    if layout not in ('le10','mipi'):raise ValueError('unknown packing')
    result=array('H')
    for a,b,c,d,e in struct.iter_unpack('5B',raw):
        if layout=='le10':
            result.extend((a|((b&3)<<8),(b>>2)|((c&15)<<6),(c>>4)|((d&63)<<4),(d>>6)|(e<<2)))
        else:
            result.extend(((a<<2)|(e&3),(b<<2)|((e>>2)&3),(c<<2)|((e>>4)&3),(d<<2)|(e>>6)))
    return result
def make_dng(samples,cfa,black=0,full=False,neutral=(1,1,1),white=1023):
    if len(samples)!=W*H or samples.typecode!='H' or max(samples)>white:raise ValueError('invalid sensor plane')
    if cfa not in ('BGGR','GBRG','GRBG','RGGB') or not 0<=black<1023:raise ValueError('invalid CFA or black level')
    entries={}
    def add(key,kind,*values):
        fmt={1:'B',2:'B',3:'H',4:'I',5:'I',10:'i'}[kind]
        entries[key]=(kind,len(values)//(2 if kind in (5,10) else 1),struct.pack('<'+fmt*len(values),*values))
    def string(key,value):add(key,2,*value.encode('ascii'),0)
    for k,v in [(254,0),(256,W),(257,H),(273,0),(278,H),(279,W*H*2),(50717,white)]:add(k,4,v)
    for k,v in [(258,16),(259,1),(262,32803),(274,1),(277,1),(284,1),(50711,1),(50714,black),(50778,21)]:add(k,3,v)
    string(270,'Uncalibrated test conversion. Verify sensor packing and color before use.')
    string(271,'Kodak');string(272,'Charmera v008 experimental');string(305,'Charmera R10 lab')
    add(33421,3,2,2);add(33422,1,*('RGB'.index(k) for k in cfa))
    add(50706,1,1,4,0,0);add(50707,1,1,1,0,0)
    string(50708,'Kodak Charmera v008 uncalibrated '+cfa)
    add(50710,1,0,1,2);add(50713,3,1,1)
    add(50718,5,1,1,1,1);add(50719,4,*((0,0) if full else (160,0)));add(50720,4,*((W,H) if full else (960,720)))
    add(50829,4,0,0,H,W)
    # Assumed linear sRGB-like response under D65. No v008 color measurements yet.
    matrix=(3240454,-1537139,-498531,-969266,1876011,41556,55643,-204026,1057225)
    add(50721,10,*(i for m in matrix for i in (m,1000000)))
    add(50728,5,*(i for v in neutral for i in (int(round(v*1000000)),1000000)))
    base=8+2+12*len(entries)+4
    def align(n):return (n+3)&~3
    pos=align(base)+sum(align(len(x)) for _,_,x in entries.values() if len(x)>4)
    add(273,4,pos)
    head=bytearray(b'II*\0'+struct.pack('<IH',8,len(entries)))
    extra=bytearray(align(base)-base)
    for k,(kind,n,x) in sorted(entries.items()):
        if len(x)>4:
            ptr=base+len(extra);extra.extend(x.ljust(align(len(x)),b'\0'));x=struct.pack('<I',ptr)
        head.extend(struct.pack('<HHI4s',k,kind,n,x))
    head.extend(bytes(4));head.extend(extra)
    if len(head)!=pos:raise ValueError('invalid strip offset')
    plane=samples[:]
    if sys.byteorder!='little':plane.byteswap()
    return bytes(head)+plane.tobytes()
def white_balance(plane,jpeg,black=0):
    """As-shot neutral from the camera's own JPEG of the same scene (taken ~0.5 s later).
    Compares mean linear R, G, B of the RAW's centre 960x720 (what the JPEG covers) with the
    JPEG, ignoring clipped and very dark areas. Needs numpy and Pillow; returns (1,1,1) without."""
    try:
        import numpy as np
        from PIL import Image
    except ImportError:
        return (1,1,1)
    a=np.frombuffer(plane.tobytes(),dtype='<u2').reshape(H,W).astype(np.float64)-black
    a=a[:,160:1120]
    r,g,b=a[1::2,1::2],(a[0::2,1::2]+a[1::2,0::2])/2,a[0::2,0::2]   # BGGR: B at (0,0), R at (1,1)
    j=np.asarray(Image.open(jpeg).convert('RGB').resize((480,360)),dtype=np.float64)/255
    j=np.where(j<=0.04045,j/12.92,((j+0.055)/1.055)**2.4)
    raw=np.stack([r,g,b],-1)
    ok=(raw.max(-1)<0.9*(1023-black))&(raw.min(-1)>0.02*(1023-black))&(j.max(-1)<0.97)&(j.min(-1)>0.01)
    if ok.sum()<2000:return (1,1,1)
    rm,jm=raw[ok].mean(0),j[ok].mean(0)
    n=(rm/jm)/(rm[1]/jm[1])
    return tuple(float(x) for x in n)
def convert(src,dst,layout,cfa,black,first,full=False,jpeg=None):
    head=src.read_bytes()[:32]
    if head[:4]==b'CS16':          # long exposure: sum of `frames` 10-bit frames
        frames,trail=struct.unpack_from('<I',head,16)[0],struct.unpack_from('<I',head,24)[0]
        if not 1<=frames<=64 or src.stat().st_size!=32+W*H*2:raise ValueError('bad S16 file')
        plane=array('H',src.read_bytes()[32:])
        if sys.byteorder!='little':plane.byteswap()
        neutral=(1,1,1)
        if jpeg is None:
            guess=src.resolve().parent.parent/'DCIM'/(src.stem+'.jpg')
            jpeg=guess if guess.exists() else None
        if jpeg and cfa=='BGGR':
            avg=plane if trail else array('H',(v//frames for v in plane))
            neutral=white_balance(avg,jpeg,black)
        n=1 if trail else frames      # trail (lighten) keeps the brightest 10-bit value
        data=make_dng(plane,cfa,black*n,full,neutral,1023*n)
        with dst.open('xb') as f:f.write(data)
        return frames
    if not 0<=first<=8:raise ValueError('first row must be between 0 and 8')
    if src.stat().st_size!=1164848:raise ValueError('wrong file size')
    seq,payload=check(src.read_bytes())
    active=payload[first*1600:(first+H)*1600]
    from coverage_r10 import candidates,gaps
    if first not in candidates(gaps(payload)):
        raise ValueError('unwritten sensor bytes in selected image')
    plane=unpack(active,layout)
    if min(plane)==max(plane):raise ValueError('constant image, check the capture')
    neutral=(1,1,1)
    if jpeg is None:
        guess=src.resolve().parent.parent/'DCIM'/(src.stem+'.jpg')
        jpeg=guess if guess.exists() else None
    if jpeg and cfa=='BGGR':
        neutral=white_balance(plane,jpeg,black)
    data=make_dng(plane,cfa,black,full,neutral)
    with dst.open('xb') as f:
        if f.write(data)!=len(data):raise IOError('short write')
        f.flush();os.fsync(f.fileno())
    return seq
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('source',type=Path)
    p.add_argument('--packing',required=True,choices=['le10','mipi'])
    p.add_argument('--cfa',required=True,choices=['BGGR','GBRG','GRBG','RGGB'])
    p.add_argument('--first',type=int,default=0);p.add_argument('--black',type=int,default=0)
    p.add_argument('--output',type=Path,required=True)
    p.add_argument('--jpeg',type=Path,help='matching camera JPEG for white balance (default: ../DCIM/<same name>.jpg)')
    p.add_argument('--full',action='store_true',help='show the whole 1280x720 sensor (no 4:3 crop)')
    a=p.parse_args()
    if a.output.suffix.lower()!='.dng':p.error('use a .dng output filename')
    try:seq=convert(a.source,a.output,a.packing,a.cfa,a.black,a.first,a.full,a.jpeg)
    except (ValueError,OSError) as e:p.error(str(e))
    print('Saved shot',seq,'with provisional color. Keep the original R10.')
