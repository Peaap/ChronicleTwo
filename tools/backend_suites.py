"""Run native backend suites against disposable profiles. The fixture source is read-only."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time

from backend_replay import digest

SUITES = {
    "memory": "MgMemory.*:CtArena.*:SceneResourceLifetime.*",
    "input": "DeveloperMode.*:ActionInput.*:CameraMouse.*:CameraStick.*:CameraZoom.*:InputStickSettings.*:FirstPersonWalk.*",
    "assets": "AssetDirectory.*:AssetMemberNames.*:AudioTrackCache.*:DataArchive.*:DatapacksPng.*:EventAssetPaths.*:NativeConfigLoaders.*:NativeModel.*:NativeReservedTexture.*",
    "campaign": "NativeGame.*:CardsAndCollisions/SaveSlotImportTest.*:GeoramaParts.*:GeoramaTiming.*:AquariumTiming.*:DngStatus.*:MenuWorkspace.*",
    "effects": "DungeonEffectMemory.*:DungeonEffectsTiming.*:EffectListDraw.*:EffectListLoad.*:EffectScriptTags.*:EffectSprites.*:MenuEffectTiming.*:NativeEffectBase.*:NativeEffectTiming.*:MgTanime.*:MgTanimeGpu.*",
    "world": "SceneAssignmentViews.*:SceneDeleteMap.*:SceneLoadMapBuffer.*:SceneMapLifetime.*:SceneReadStorage.*:SceneStackStorage.*:EventCleanup.*:Physics11.*:VerticalCollision.*",
    "presentation": "MglibPresent.*",
    "timing": "FishingTiming.*:CharacterEffectMemory.*:CharacterMetadata.*:DamagePresentation.*:EventVectorStride.*:GameUtilAsm.*:GameplayTimingCamera.*:GameplayTimingSites.*:MgFrameAsm.*:MgFramePositionDeathTest.*:NativeCharacterRetail.*:StrideFix.*",
    "jobs": "JobPool.*:LoadPipeline.*:DataRead.*",
    "combat": "CombatWindow.*:CombatTiming.*:MachineGun.*:ProjectileStride.*:BuggyRetailFrames.*:CollisionAsm.*",
    "monsters": "Monster*.*:ActorRegistry.*:MoreMonsters/*",
    "dungeons": "NativeDungeon*.*:*AutoMap*:*FloorSnapshot*",
    "animation": "AnimationPose.*:CharacterMotion*.*:CharacterExtMotion.*:PlayerTiming.*:VisualMotion*.*",
    "inventory": "Item*.*:ShopMouse.*:MenuItemUse.*:WeaponBuildUpPlan.*:FishingRewards.*",
    "save": "SaveSlotTest.*:SaveJson.*:SaveConversion.*:DatapacksTest.*",
    "render": "MgShadow*.*:MgTexture*.*:MgVisual*.*:GfxRenderThread.*",
    "npc": "LuauRuntime.*:ScriptExecutionValidation.*:ScriptOrder.*:EventArgData.*:MenuCharacterLayout.*",
}


def hashes(folder):
    return {f.relative_to(folder).as_posix():digest(f.read_bytes()) for f in folder.rglob("*") if f.is_file()}


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("exe", type=Path)
    p.add_argument("--data", required=True, type=Path)
    p.add_argument("--out", required=True, type=Path)
    p.add_argument("--fixtures", type=Path, help="directory of test saves to copy into a temporary profile")
    p.add_argument("--pack-copy", type=Path, help="isolated data.zip and GeoraMod directory for native pack review")
    p.add_argument("--suites", nargs="+", choices=SUITES, default=list(SUITES))
    a = p.parse_args()
    exe = a.exe.resolve(strict=True)
    if a.fixtures and a.out.resolve().is_relative_to(a.fixtures.resolve(strict=True)):
        p.error("Use a separate output directory")
    a.out.mkdir(parents=True, exist_ok=True)
    root = Path(tempfile.mkdtemp(prefix="native-", dir=a.out.resolve()))
    print(root, flush=True)
    env = {k:v for k,v in os.environ.items() if not k.upper().startswith(("DC2_", "KZ_", "GTEST_"))}
    env.update(DC2_DATA=str(a.data.resolve()), DC2_NATIVE_60="1", KZ_RENDER_THREAD="off",
               DC2_GAME_SRC=str(Path(__file__).resolve().parents[1]/"game/src"))
    if a.fixtures:
        copy = root/"fixture-copy"
        shutil.copytree(a.fixtures,copy)
        env["DC2_TEST_SAVE_COPIES"] = str(copy)
        before = hashes(copy)
    if a.pack_copy:
        pack = a.pack_copy.resolve(strict=True)
        if not (pack/"data.zip").is_file() or not (pack/"GeoraMod").is_dir():
            p.error("--pack-copy needs both data.zip and GeoraMod")
        env["DC2_R5_PACK_COPY"] = str(pack)
    report = dict(executable=digest(exe.read_bytes()), suites={}, failed=[])
    for name in dict.fromkeys(a.suites):
        run = root/name
        for key in ("APPDATA", "LOCALAPPDATA", "TEMP", "TMP", "DC2_SAVE", "DC2_RUN_DIR"):
            directory = run/key
            directory.mkdir(parents=True)
            env[key] = str(directory)
        output = run/"tests.json"
        start = time.monotonic()
        try:
            child = env.copy()
            if name == "presentation":
                child.pop("KZ_RENDER_THREAD", None)
                child.pop("DC2_NATIVE_60", None)
            with (run/"tests.log").open("wb") as log:
                proc = subprocess.run([str(exe),"--gtest_filter="+SUITES[name],"--gtest_output=json:"+str(output)],
                    env=child, cwd=exe.parent, stdout=log, stderr=subprocess.STDOUT, timeout=240,
                    creationflags=getattr(subprocess,"CREATE_NO_WINDOW",0)|getattr(subprocess,"BELOW_NORMAL_PRIORITY_CLASS",0))
            data = json.loads(output.read_bytes())
            rows = [t for suite in data["testsuites"] for t in suite["testsuite"]]
            passed = sum(t.get("result")=="COMPLETED" and not t.get("failures") for t in rows)
            skipped = sum(t.get("result")=="SKIPPED" for t in rows)
            record = dict(exit=proc.returncode, passed=passed, skipped=skipped, failures=data["failures"])
            # A raster-only build has no ray queries. Keep the skip visible in the report.
            skipped_names = [suite["name"]+"."+t["name"] for suite in data["testsuites"]
                             for t in suite["testsuite"] if t.get("result")=="SKIPPED"]
            record["skipped_tests"] = skipped_names
            unexpected = set(skipped_names) - {"MgVisual.RaySceneIncludesOffCameraMapMeshWithStructuralParent"}
            if proc.returncode or not passed or unexpected or data["failures"] or data.get("errors"):
                report["failed"].append(name)
        except (OSError, ValueError, KeyError, subprocess.TimeoutExpired) as error:
            record = dict(error=str(error))
            report["failed"].append(name)
        record["seconds"] = round(time.monotonic()-start, 2)
        report["suites"][name] = record
        print(name, record, flush=True)
        if a.fixtures and hashes(copy) != before:
            report["failed"].append("fixture changed")
        (root/"summary.json").write_text(json.dumps(report,indent=2), encoding="utf8")
        if "fixture changed" in report["failed"]:
            break
    return int(bool(report["failed"]))


if __name__ == "__main__":
    raise SystemExit(main())
