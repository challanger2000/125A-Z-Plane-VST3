# Independent public synthetic reference, not the original filter bank.
import struct
from pathlib import Path
out=bytearray()
for _ in range(4):
    for f in range(56):
        for pr in range(3):
            gain=1.-.5*(.5 if pr==0 else 1.)*(pr*.5) if f else 1.
            for n in range(1024):
                l=.015625 if n==0 else ((n*17+3)%53-26)/65536.
                r=-.0078125 if n==5 else ((n*11+7)%31-15)/65536.
                out+=struct.pack('<ff',l*gain,r*gain)
assert len(out)==5505024
Path('synthetic-reference.f32').write_bytes(out)
bad=bytearray(out)
bad[0:4]=struct.pack('<f',.75)
Path('bad-reference.f32').write_bytes(bad)
