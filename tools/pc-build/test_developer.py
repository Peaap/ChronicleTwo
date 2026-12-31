"""Native Developer Mode replay, using only temporary profiles and mounted fixture data."""
import argparse
import json
import os
from pathlib import Path
import shutil
import tempfile
import zipfile

from test_profile_home import run, check

DOWN, OK, BACK, RIGHT = ["down"], ["cross"], ["circle"], ["right"]
ENABLE = ["left", "cross"] + DOWN*3 + OK*2
TRACE = DOWN*4 + OK*2 + BACK
TIMING = DOWN + OK*2 + BACK
LAB = ["up"]*4 + OK
RECORD = DOWN*2 + RIGHT + DOWN + OK
PLAY = DOWN*2 + OK*3


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--data", type=Path, required=True)
    args=parser.parse_args()
    build=args.build.resolve()
    root=Path(tempfile.mkdtemp(prefix="r12-data-",dir=build))
    data=root/"data.zip"
    os.link(args.data.resolve(),data)
    shutil.copyfile(args.data.with_name("data.json"),root/"data.json")

    def play(name,actions,fixture=None):
        profile=run(build,data,ENABLE+actions,name,phase="r12",size="1280x720",plugin_fixture=fixture)
        log=(profile/"run.log").read_text(errors="replace")
        check("home: page=developer" in log, "Developer page not open")
        check("developer: error" not in log, "Menu error")
        check((profile/"saves/saves/test.bin").read_bytes()==b"archive exactly as written","Save changed")
        for line in log.splitlines():
            if line.startswith(("developer:", "lab ready", "lab replay", "home: retired", "home: page=")):
                print(line,flush=True)
        return profile,log

    play("overview", [])
    wait=[""]*45
    steps=TRACE+TIMING+LAB+RECORD+wait+DOWN+OK*3+wait+DOWN*5+OK+["up"]+OK+DOWN+OK
    # Move during the first capture, then use only the recorded input for playback.
    for offset in range(22,28):
        steps[len(TRACE+TIMING+LAB+RECORD)+offset]="128 0 128 128"
    def autosave_on(profile):
        config = profile / "config.json"
        settings = json.loads(config.read_text())
        settings["game"]["autosave"] = True
        config.write_text(json.dumps(settings))

    rec,log=play("record",steps,autosave_on)
    check(json.loads((rec/"config.json").read_text())["game"]["autosave"], "Autosave setting changed")
    check("developer: Recorded" in log,"Missing recording")
    check("developer: Replay complete" in log,"Playback failed")
    report=json.loads(next((rec/"Developer/Reports").glob("*.json")).read_text())
    print(report["summary"],len(report["events"]))
    check(len(report["work_and_interval_ms"])>=600,"Not enough ticks")
    check(any(e["kind"]=="Floor enter" for e in report["events"]),"No floor enter")
    check("developer: Replay complete   /   300 ticks" in log and log.count("lab ready stage=0")==2,"Bad replay")
    check(log.count("home: page=developer")==3,"Did not return twice")
    check(not any(e["kind"].startswith("Autosave") for e in report["events"]),"Autosave in lab")
    original=next((rec/"Developer/Recordings").glob("*/actions.dcl"))
    check(json.loads(original.with_name("session.json").read_text())["ticks"]==300,"Missing tick count")

    positions = [line.split()[4:7] for line in original.read_text().splitlines() if line.startswith("C ")]
    check(any(abs(float(p[i])-float(positions[0][i]))>1 for i in (0,2) for p in positions),"Player never moved")
    def damaged(profile):
        target=profile/"Developer/Recordings/short"
        shutil.copytree(original.parent,target)
        tape=target/"actions.dcl"
        tape.write_bytes(b"".join(tape.read_bytes().splitlines(keepends=True)[:100]))

    _,log=play("short",PLAY+wait,damaged)
    check("developer: Replay diverged" in log and log.count("home: page=developer")==2,"Short file not rejected")

    art=root/"GeoraMod"
    art.mkdir()
    (art/"mods.json").write_text(json.dumps(dict(schema_version=1,load_order=["Samples"])))
    with zipfile.ZipFile(data) as base,zipfile.ZipFile(art/"Samples.zip","w") as pack:
        pack.writestr("000lab/texture.png",base.read("textures/map/s/s19/s19_0.png"))
    _,log=play("asset",DOWN*3+OK*4+[""]*10)
    check("developer: page=7 " in log,"Missing image preview")
    _,log=play("lab",DOWN+OK+RIGHT*4)
    check("developer: page=1 " in log,"Missing stage page")
    # Repeat a different stage, open the actor report and page through it.
    extra=TRACE+["up"]*3+OK+RIGHT*4+DOWN+OK+DOWN+RIGHT+DOWN+OK+wait+DOWN*3+OK+DOWN*2+OK+OK
    _,log=play("history",extra)
    check("lab ready stage=4" in log and log.count("developer: page=9 ")>=2,"Actor report failed")
    print("PASS lab, replay, truncation, event export, timings, actor pages and mounted PNG")


if __name__ == "__main__":
    main()
