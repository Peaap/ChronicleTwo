"""Run one isolated surface-less test at a time. Stop on first fault by default."""
import argparse, hashlib, json, os, re, subprocess, time, msvcrt, shutil
from pathlib import Path
here=Path(__file__).resolve().parent
build=here.parents[2]/'windows-native-build'
exe=build/'ct_gpu_stress.exe'
p=argparse.ArgumentParser()
p.add_argument('batch')
p.add_argument('--replay',type=Path,default=here/'startup.trace')
p.add_argument('--launches',type=int,default=1)
p.add_argument('--iterations',type=int,default=1)
p.add_argument('--devices',type=int,default=1,help='renderer creations per process')
p.add_argument('--allocation',choices=['default','dedicated','aligned','page','paired','compare','pages','private','split'],default='default',
               help='paired: default/dedicated; compare: default/64 KiB alignment/new initialization')
p.add_argument('--new',action='store_true')
p.add_argument('--validate',action='store_true')
p.add_argument('--continue-loss',action='store_true')
args=p.parse_args()
if args.new and args.allocation=='compare':p.error('compare already includes the new path')
if not re.fullmatch('[a-zA-Z0-9_-]+',args.batch) or min(args.iterations,args.launches,args.devices)<1 or args.devices>1000:p.error('invalid batch')
runs=build/'fault-runs'
runs.mkdir(exist_ok=True)
lock=(runs/'serial.lock').open('a+b')
msvcrt.locking(lock.fileno(),msvcrt.LK_NBLCK,1)
batch=runs/args.batch
batch.mkdir()
trace=args.replay.resolve()
digest=lambda path:hashlib.sha256(path.read_bytes()).hexdigest()
base=dict(exe=digest(exe),trace=digest(trace),driver=subprocess.check_output(['nvidia-smi','--query-gpu=name,driver_version','--format=csv,noheader'],text=True).strip())
env={k:v for k,v in os.environ.items() if k.upper() in 'WINDIR SYSTEMROOT TEMP TMP PROGRAMDATA PROGRAMFILES PROGRAMFILES(X86) USERPROFILE HOMEDRIVE HOMEPATH LOCALAPPDATA APPDATA COMPUTERNAME USERNAME SYSTEMDRIVE COMSPEC NUMBER_OF_PROCESSORS PROCESSOR_ARCHITECTURE'.split()}
env.update(PATH=str(build)+';'+env['SYSTEMROOT']+r'\System32',KZ_TRACE_STARTUP='1',KZ_TEST_STARTUP_OVERLAP='1')
if args.new:env['CT_STRESS_NEW']='1'
if args.validate:env.update(VK_LAYER_PATH=str(build.parent/'ct-build-deps/vulkan-validation-1.4.350/sdk/Bin'),VK_INSTANCE_LAYERS='VK_LAYER_KHRONOS_validation',VK_LAYER_VALIDATE_SYNC='1')
start=time.monotonic()
losses=0
arms=['default','dedicated'] if args.allocation=='paired' else [args.allocation]
if args.allocation=='compare':arms=['default','aligned','new']
if args.allocation=='pages':arms=['default','page']
if args.allocation=='split':arms=['default','private','dedicated']
env['CT_STRESS_DEVICES']=str(args.devices)
for trial in range(args.launches*len(arms)):
    i,index=divmod(trial,len(arms))
    arm=arms[(index+i)%len(arms)]
    i+=1
    for name,on in [('CT_STRESS_DEDICATED',arm=='dedicated'),('CT_STRESS_ALIGN',arm in ('aligned','page')),
                    ('CT_STRESS_PAGE',arm=='page'),
                    ('CT_STRESS_PRIVATE',arm=='private'),
                    ('CT_STRESS_NEW',args.new or arm=='new')]:
        if on:env[name]='1'
        else:env.pop(name,None)
    d=batch/(f'{i:04}-{arm}' if len(arms)>1 else f'{i:04}')
    (d/'logs').mkdir(parents=True)
    env['KZ_PROBE_DIR']=str(d)
    cmd=[str(exe),str(trace),str(args.iterations)]
    (d/'launch.json').write_text(json.dumps(dict(**base,argv=cmd,environment=env,cwd=str(d),start=time.time()),indent=2))
    cache=batch/'warm.cache'
    if cache.exists():shutil.copyfile(cache,d/'stress.cache')
    log=d/'logs/replay.log'
    t=time.monotonic()
    with log.open('wb') as f:
        rc=subprocess.run(cmd,env=env,cwd=d,stdout=f,stderr=subprocess.STDOUT,timeout=max(90,args.devices*(args.iterations*2+25))).returncode
    s=log.read_text(errors='replace')
    elapsed=time.monotonic()-t
    lost='device lost at' in s or 'failed (-4)' in s
    valid=rc==0 and 'replay complete' in s and 'overlap=true' in s and 'submitting serial=2 slot=1 buffers=2' in s and not re.search(r'VUID-|SYNC-HAZARD|Validation Error',s)
    cycles=s.count('device cycle=')
    valid=valid and cycles==args.devices and s.count('submitting serial=2 slot=1 buffers=2')==cycles
    valid=valid and ('replay policy=new' if 'CT_STRESS_NEW' in env else 'replay policy=original') in s
    status='lost' if lost else 'pass' if valid else 'invalid'
    if lost:
        losses+=1
        with (d/'owner.txt').open('w') as f:
            subprocess.run(['python',str(here/'fault-owner.py'),str(d)],stdout=f,stderr=subprocess.STDOUT)
    (d/'result.json').write_text(json.dumps(dict(status=status,arm=arm,cycles_started=cycles,rc=rc,seconds=elapsed,iterations_started=s.count('replay iteration=')),indent=2))
    if status!='pass' or i==1 or i%20==0 or i==args.launches:
        print(i,status,'losses',losses,'elapsed',round(time.monotonic()-start,2),flush=True)
    if not valid and not (lost and args.continue_loss):raise SystemExit(1)
    if valid and (d/'stress.cache').exists():
        if not cache.exists():(d/'stress.cache').replace(cache)
        else:(d/'stress.cache').unlink()
raise SystemExit(1 if losses else 0)
