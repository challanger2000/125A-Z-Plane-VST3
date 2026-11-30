# Public synthetic backend reference, independent from the test runner.
import struct
from pathlib import Path
out=bytearray()
for rate in (44100,48000,96000,192000):
    for f in range(56):
        for m in range(4):
            n=int(rate*.25)
            for t in range(n):
                if t%257 and t+1!=n: continue
                scale=1 if t<int(rate*.09) else .03 if t<int(rate*.17) else .7
                gain=1-.5*.81*.37 if f else 1.
                l=scale*((t*17+3)%53-26)*.002
                r=scale*((t*11+7)%31-15)*.003
                out+=struct.pack('<ff',l*gain,r*gain)
Path('synthetic-mod.f32').write_bytes(out)
bad=bytearray(out);bad[:4]=struct.pack('<f',.75)
Path('bad-mod.f32').write_bytes(bad)
