"""Probe exit reachability and normal action/item dispatch across seeds in disposable offscreen Windows profiles."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
import os
import msvcrt
from collections import Counter
from pathlib import Path
import re
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--build', type=Path, default=root.parent / 'windows-native-build')
parser.add_argument('--data', type=Path, required=True)
parser.add_argument('--jobs', type=int, default=2)
parser.add_argument('--seeds', type=int, nargs='+', default=[1234, 91873, 772901])
parser.add_argument('--frames', type=int, default=240)
parser.add_argument('--verify', type=Path, help='Recheck a completed matrix directory without launching the game')
parser.add_argument('--only', nargs='+', help='stage:floor pairs')
args = parser.parse_args()
build = args.build.resolve()
(build / 'launcher-check').mkdir(exist_ok=True)
suite = args.verify or Path(tempfile.mkdtemp(prefix='exit-check-', dir=build / 'launcher-check'))
print(suite, flush=True)
cases = []
for stage in range(7):
    doc = root / f'game/gameplay/menu/dngmap/dflr{stage}.cfg.json'
    cells = json.loads(doc.with_name(f'dmap{stage}.cfg.json').read_text(encoding='utf8'))['cells']
    rooms = {c['room']['floor_id']: c['room'].get('options', []) for c in cells if 'room' in c}
    for row in json.loads(doc.read_text(encoding='utf8'))['floors']:
        floor = row['floor']
        if floor and (floor in rooms or args.only) and (not args.only or f'{stage}:{floor}' in args.only):
            cases.append((stage, floor, row['info']['fast_destroy_time'], row['info']['seal'], bool(rooms.get(floor))))


def run(case):
    stage, floor, timer, sealed, special, seed = case
    path = suite / f'{stage}-{floor}-{seed}'
    log = path / 'run.log'
    if not args.verify:
        (path/'saves').mkdir(parents=True)
        (path/'balance.json').write_text('{"preset":"Enhanced"}')
        (path/'config.json').write_text('{"game":{"dialogue_auto_advance":true,"autosave":false,"skip_intro":true},"video":{"interpolation":false,"vsync":false}}')
        controls = path/'input.txt'
        controls.write_text('30 cross\n40\n120 cross\n130\n180 cross\n190\n240 cross\n250\n360 cross\n370\n480 cross\n490\n600 cross\n610\n720 cross\n730\n')
        env = {k:v for k,v in os.environ.items() if not k.startswith('DC2_')}
        env.update(DC2_NATIVE_60='1', DC2_TIMING_REPLAY='back-floor', DC2_BACK_TEST='routes')
        cmd = [build/'darkchronicle-raster-build.exe','--offscreen','--window','256x144','--jump',
               f'dungeon:{stage}:{floor}','--fast-load','--run-dir',path,'--save',path/'saves',
               '--data',args.data.resolve(),'--input',controls,'--seed',str(seed),'--frames',str(max(args.frames, 820) if sealed else args.frames),
               '--skip-events','--invincible']
        with log.open('wb') as stream:
            try:
                rc = subprocess.run(cmd,cwd=build,env=env,stdout=stream,stderr=subprocess.STDOUT,timeout=90).returncode
            except subprocess.TimeoutExpired:
                return 'TIMEOUT'
        if rc:
            return f'CRASH_{rc}'
    if not log.exists():
        return 'MISSING'
    text = log.read_text(errors='replace')
    result = re.search(fr'route-check {stage} {floor} {seed} (\w+).*', text)
    if result:
        if result[1] == 'PASS':
            script = re.search(r'RUN SYS_SCRIPT (3[0-3]0)\b', text[result.end():])
            mask = re.search(r'mask=(\d+)', result[0])
            if not script or not mask or not (int(mask[1]) & (1 << ((int(script[1])-300)//10))):
                return 'NO_EXIT_SCRIPT'
        return result[0].split(maxsplit=4)[4]
    if special and not timer and 'RUN SYS_SCRIPT 1010' in text and 'route-check' not in text:
        return 'SPECIAL'
    return 'NO_RESULT'

cases = [(*case,seed) for seed in args.seeds for case in cases]
counts = Counter()
with (build/'.kazarov-build.lock').open('a+b') as lock, ThreadPoolExecutor(max_workers=args.jobs) as pool:
    lock.seek(0)
    if not args.verify:
        msvcrt.locking(lock.fileno(), msvcrt.LK_NBLCK, 1)
    with (suite/('verified.txt' if args.verify else 'results.txt')).open('w') as report:
        for i,(case,result) in enumerate(zip(cases,pool.map(run,cases)),1):
            print(case[0],case[1],case[-1],result,file=report,flush=True)
            counts[result.split()[0]] += 1
            if i%25 == 0 or i == len(cases):
                print(i,len(cases),dict(counts),flush=True)
raise SystemExit(int(not cases or any(k not in ('PASS','SPECIAL') for k in counts)))
