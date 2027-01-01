"""Run every numbered dungeon floor in disposable offscreen Windows profiles."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
import os
import msvcrt
from pathlib import Path
import re
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--build', type=Path, default=root.parent / 'windows-native-build')
parser.add_argument('--data', type=Path, required=True)
parser.add_argument('--jobs', type=int, default=2)
parser.add_argument('--full-bag', action='store_true', help='Test blocked claims on empty reward stacks')
parser.add_argument('--verify', type=Path, help='Recheck a completed matrix directory without launching the game')
parser.add_argument('--only', nargs='+', help='stage:floor pairs')
args = parser.parse_args()
build = args.build.resolve()
(build / 'launcher-check').mkdir(exist_ok=True)
suite = args.verify or Path(tempfile.mkdtemp(prefix='floor-matrix-', dir=build / 'launcher-check'))
print(suite, flush=True)
cases = []
for stage in range(7):
    doc = root / f'game/gameplay/menu/dngmap/dflr{stage}.cfg.json'
    cells = json.loads(doc.with_name(f'dmap{stage}.cfg.json').read_text(encoding='utf8'))['cells']
    rooms = {c['room']['floor_id']: c['room'].get('options', []) for c in cells if 'room' in c}
    for row in json.loads(doc.read_text(encoding='utf8'))['floors']:
        floor = row['floor']
        if floor in rooms and floor and (not args.only or f'{stage}:{floor}' in args.only):
            cases.append((stage, floor, row['info']['fast_destroy_time'], row['info']['seal'], bool(rooms[floor])))

def replay(case):
    stage, floor, timer, sealed, special = case
    d = suite / f'{stage}-{floor}'
    if args.verify:
        return check(d, case, args.full_bag and not special)
    (d / 'saves').mkdir(parents=True)
    (d / 'balance.json').write_text('{"preset":"Enhanced"}')
    (d / 'config.json').write_text('{"game":{"dialogue_auto_advance":true,"autosave":true,"skip_intro":true},"video":{"interpolation":false,"vsync":false}}')
    schedule = "30 cross\n40\n185 l2\n340\n430 l2\n540\n600 cross\n610\n720 cross\n730\n840 cross\n850\n970 cross\n980\n1120 l2\n1240\n"
    schedule += "1630 l2\n1720\n"  # Second return. Another L2 would enter a third time.
    frames = 2450
    env_full = args.full_bag and not special
    (d / 'schedule.input').write_text(schedule)
    env = {k:v for k,v in os.environ.items() if not k.startswith('DC2_')}
    env.update(DC2_NATIVE_60='1', DC2_TIMING_REPLAY='back-floor', DC2_GAMEPLAY_STATS='1', DC2_BACK_TEST='save', DC2_BACK_ARRIVAL='1')
    if env_full:
        env['DC2_BACK_FULL'] = '1'
    cmd = [build/'darkchronicle-raster-build.exe','--offscreen','--window','320x180','--jump',
           f'dungeon:{stage}:{floor}','--fast-load','--run-dir',d,'--save',d/'saves','--data',
           args.data.resolve(),'--input',d/'schedule.input','--seed',str(1234+floor),
           '--frames',str(frames),'--skip-events']
    log = d / 'run.log'
    with log.open('wb') as stream:
        try:
            rc = subprocess.run(cmd,cwd=build,env=env,stdout=stream,stderr=subprocess.STDOUT,timeout=100).returncode
        except subprocess.TimeoutExpired:
            return 'TIMEOUT'
    if rc:
        return f'FAIL rc={rc}'
    return check(d, case, env_full)


def check(d, case, env_full):
    stage, floor, timer, sealed, special = case
    log = d / 'run.log'
    if not log.is_file():
        return 'MISSING'
    s = log.read_text(errors='replace')
    if 'wood FAIL' in s or 'floor-snapshot FAIL' in s:
        return 'FAIL'
    if special and not timer and 'RUN SYS_SCRIPT 1010' in s and 'wood gate=' not in s and 'wood state=2' not in s:
        return 'EXCLUDED'
    if re.search(r'wood excluded (fixed=1|fixed=0 boss=1)',s):
        return 'EXCLUDED'
    item = re.search(r'wood item=(\d+) count=(\d+) before=(\d+)',s)
    if not item:
        return 'NO_CHEST'
    i,n,b = map(int,item.groups())
    total = b+n
    checks = ['wood PASS locked tile', 'wood rejected repeated claim', 'wood PASS payout', 'wood PASS revisit',
              *(f'wood PASS return={trip} item={i} total={total}' for trip in (1, 2))]
    if s.count('area switched back=1 enemies=3 parent=0') != 2:
        return 'BAD_GUARDS'
    if env_full and b:
        checks.append('wood merging existing stack')
    if env_full and not b:
        checks.append('wood blocked full bag')
        if n > 1:
            checks.append('wood blocked partial stack')
    if any(s.count(c) != 1 for c in checks):
        return 'INCOMPLETE'
    slots = list((d/'saves'/'saves').glob('*.json'))
    manual = [p for p in slots if p.name != 'autosave.json']
    if len(manual) != 1 or len(slots) != 2 or 'wood arrival saved' not in s:
        return 'MISSING_SAVE'
    for path in slots:
        doc = json.loads(path.read_text(encoding='utf8'))
        user = doc['save']['user_data']
        if path.name == 'autosave.json':
            if 'dungeonSnapshot' in doc.get('pc', {}).get('progression', {}).get('data', {}) or user['money'] == 137:
                return 'UNEXPECTED_AUTOSAVE'
            continue
        snap = doc['pc']['progression']['data']['dungeonSnapshot']
        visit = snap['backFloor']
        if visit['route'] != 1 or not visit['spawned'] or visit['keyStage'] != stage or not visit.get('inactiveV1'):
            return 'BAD_VISIT'
        if 'parent' in snap or (snap['active']['stage'], snap['active']['floor']) != (stage, floor):
            return 'BAD_ROUTE'
        quantity = sum(slot.get('item', slot.get('attach', {})).get('num', 1)
                       for slot in user['used_data'] if slot['item_no'] == i)
        if quantity != total or user['money'] != 137 or user['chara_data'][0]['equip'][0]['weapon']['abs']['now'] != 3:
            return 'BAD_PAYOUT'
    return 'PASS'

with (build/'.kazarov-build.lock').open('a+b') as lock, ThreadPoolExecutor(max_workers=args.jobs) as pool, (suite/('verified.txt' if args.verify else 'results.txt')).open('w') as report:
    lock.seek(0)
    if not args.verify:
        msvcrt.locking(lock.fileno(), msvcrt.LK_NBLCK, 1)
    failed = not cases
    for case, status in zip(cases, pool.map(replay,cases)):
        print(*case,status,file=report,flush=True)
        print(*case,status,flush=True)
        failed |= status not in ('EXCLUDED','PASS')
raise SystemExit(int(failed))
