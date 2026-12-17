"""Read-only scan of candidate active areas for untouched diagnostic memory."""
from verify_pair import check
from pathlib import Path
def _fill(i):
    """Bytes the camera wrote before the transfer, at buffer offset i: once.1 used a byte
    pattern, rawj.2 and later a word pattern. Either one surviving means untouched memory."""
    w=(((i>>2)*0x9E3779B1)^0x5A5AA5A5)&0xffffffff
    return (((i*73)^(i>>8)^165)&255,(w>>(8*(i&3)))&255)
def gaps(payload):
    if len(payload)!=1164800:raise ValueError('wrong sensor buffer size')
    run=0
    for j,v in enumerate(payload):
        i=65536+j
        if v in _fill(i):
            run+=1
        else:
            if run>=32:yield j-run,j
            run=0
    if run>=32:yield len(payload)-run,len(payload)
def candidates(holes):
    holes=list(holes)
    return [r for r in range(9) if all(min(end,(r+720)*1600)-max(start,r*1600)<32 for start,end in holes)]
if __name__=='__main__':
    import sys
    for path in sys.argv[1:]:
        seq,data=check(Path(path).read_bytes())
        missing=list(gaps(data))
        print('Shot',seq,'untouched runs',len(missing),'first 10 byte ranges',missing[:10])
        print('Possible first rows based on coverage alone',candidates(missing))
