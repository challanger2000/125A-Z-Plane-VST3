"""Validate the P028 R3 timing matrix independently of the stale workflow count."""
import collections
import csv
import hashlib
import io
import math
import re
import sys
import zipfile
from pathlib import Path

HOST = 'r2/host-artifact/125A Z-Plane.vst3/Contents/x86_64-win/125A Z-Plane.vst3'
HOST_SHA = '96a73b8ca1a3e5a7c5355434099dca42a9b13aa283ce54c3ca62251b03fa718e'
R3_SHA = '26cc9bf48e73666cf45e0ed4904464aba3be812473dfb7ea63ffd32f929c83cf'
RATES = (44100, 48000, 88200, 96000, 176400, 192000)
FILTERS = (2, 22, 55)
HEADER = 'mode,rate,filter,instances,block,budget_us,wall_us,thread_cycles,start_late_us,complete_us'.split(',')
TIMING = 'PASS timing data complete matched cases=18 unpaced callbacks=288 paced groups=64 (measurement completion only; not deadline qualification or ASIO)'

def need(ok, reason):
    if not ok:
        raise ValueError(reason)

def unique_line(text, pattern):
    need(len(re.findall(pattern, text, re.M)) == 1, 'missing or duplicate marker: ' + pattern)

def timing(text, report):
    need([s for s in report.splitlines() if s.startswith('PASS ')] == [TIMING], 'wrong timing completion marker')
    need(not re.search(r'^FAIL(?:\s|$)', report, re.M), 'timing failure marker')
    reader = csv.DictReader(io.StringIO(text))
    need(reader.fieldnames == HEADER, 'CSV header')
    expected = collections.Counter((mode, rate, f, 1, b) for mode in ('wall-only', 'profiled') for rate in RATES for f in FILTERS for b in range(8))
    expected.update((mode, rate, 2, 4, b) for mode in ('paced-moderate', 'paced-dense') for rate in (48000, 96000) for b in range(16))
    actual = collections.Counter()
    wall_misses = period_misses = 0
    for row in reader:
        need(None not in row and all(v is not None for v in row.values()), 'invalid CSV row')
        key = (row['mode'], int(row['rate']), int(row['filter']), int(row['instances']), int(row['block']))
        actual[key] += 1
        budget, wall, cycles, late, complete = (float(row[k]) for k in HEADER[5:])
        need(all(math.isfinite(x) for x in (budget, wall, cycles, late, complete)), 'nonfinite measurement')
        need(math.isclose(budget, 64e6 / key[1], rel_tol=1e-8) and min(wall, cycles, complete) >= 0, 'invalid measurement')
        wall_misses += wall > budget
        period_misses += complete > budget
    need(actual == expected, 'missing, duplicate or wrong timing case/block')
    return len(actual), wall_misses, period_misses

def verify(path):
    need(hashlib.sha256(path.read_bytes()).hexdigest() == R3_SHA, 'R3 archive identity')
    with zipfile.ZipFile(path) as z:
        names = z.namelist()
        need(len(names) == len(set(names)) and z.testzip() is None, 'duplicate/bad ZIP entries')
        need(hashlib.sha256(z.read(HOST)).hexdigest() == HOST_SHA, 'R2 host identity')
        need(not any(n.lower().endswith('/zplaneengine.dll') for n in names), 'not host-only')
        def read(n): return z.read(n).decode('utf-8-sig')
        need(read('host-sha256.txt').strip() == HOST_SHA, 'host receipt')
        need(read('abi-preflight.txt').strip() == 'ABI contract: 13 checks, 0 failures', 'ABI preflight')
        required = {
            'StressOracle': [r'^STRESS cases=1485 failed=0 max peak=\S+\s*$', r'^PASS 192 pulse cases; min delta=\S+\s*$', r'^PASS warm bypass dry exact; silent re-enable peak=\S+\s*$', r'^PASS dense native host cases=495 callbacks=3960 compared stereo values=506880 max error=0 max peak=\S+\s*$'],
            'PrivateOracle': [r'^PASS 672 filter/rate/profile cases; 4 additional dry cases; compared stereo values=5537792 max abs error=0; dry substitution detected for all 55 active filters\s*$'],
            'ModulationOracle': [r'^PASS 896 modulation cases; 85310400 compared stereo values \(including 168000 independent checkpoint values\), max abs error=\S+\s*$'],
            'TimingOracle': [r'^' + re.escape(TIMING) + r'\s*$'],
        }
        for name, patterns in required.items():
            old = read('old-' + name + '.txt')
            need([s for s in old.splitlines() if s.startswith(('PASS ', 'FAIL '))] == ['FAIL ABI'], 'old ABI negative ' + name)
            new = read('new-' + name + '.txt')
            need(not re.search(r'^FAIL(?:\s|$)', new, re.M), 'new oracle failure ' + name)
            need(sum(s.startswith('PASS ') for s in new.splitlines()) == sum(p.startswith('^PASS') for p in patterns), 'extra PASS marker ' + name)
            for pattern in patterns: unique_line(new, pattern)
        text, report = read('timing-smoke.csv'), read('new-TimingOracle.txt')
        result = timing(text, report)
        lines = text.splitlines()
        for bad_text, bad_report in ((text, report.replace('cases=18', 'cases=27')), (text, report + '\nFAIL ABI'), (text, report + '\n' + TIMING), ('\n'.join(lines[:-1]), report), (text + lines[-1] + '\n', report), (text.replace('wall-only,44100,2,1,0,', 'wall-only,44100,22,1,0,', 1), report)):
            try: timing(bad_text, bad_report)
            except ValueError: continue
            raise ValueError('negative timing counterexample accepted')
        return result

if __name__ == '__main__':
    rows, wall, period = verify(Path(sys.argv[1]))
    print(f'PASS R3 identity, ABI negatives, four native positives and exact timing CSV: {rows} rows; six detecting negatives')
    print(f'Historical synthetic timing only: wall misses={wall}, period misses={period}; NOT ASIO qualification')
