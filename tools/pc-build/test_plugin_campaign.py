"""Test ABI 1 campaign migrations and gameplay transactions on disposable slots."""
import argparse
import json
import os
import shutil
from pathlib import Path
import tempfile

from test_native_plugins import REPO, compile_dll, install, manifest
from test_wasm import guest, invoke, wasm, STATE


def compatibility(root, args, dll, module):
    from test_cold_campaigns import launch, require
    from test_plugin_state import verify

    # Only accept an explicitly selected, trusted previous test build.
    old = args.previous.resolve()
    data = root / "data.zip"
    os.link(args.data.resolve(), data)
    shutil.copyfile(args.data.with_name("data.json"), root / "data.json")

    def setup(profile):
        manifest(profile, install(profile, old / "field_journal.dll"),
                 dict(install(profile, old / "field_reader.dll"), read_state=True),
                 wasm(profile, "reader_wasm", (old / "reader_wasm.wasm").read_bytes(), read_state=True),
                 dict(install(profile, dll), campaign_schema=2),
                 wasm(profile, "ledger_wasm", module, campaign_schema=2))

    _, files = launch(root, data, "seed", "town:0", plugin_fixture=setup)
    saved = json.loads(next(iter(files.values())))
    records = saved["pc"]["progression"]["data"]["georamod"]
    require(records["field_ledger"]["schema"] == 2 and records["ledger_wasm"] == records["field_ledger"],
            "New examples did not save the same schema and values")
    files = {f.name: f.read_bytes() for f in args.saves.glob("*.json")}
    require(files, "No fixture saves supplied")
    def existing(profile):
        setup(profile)
        # Some saved floors have an introductory message before field control.
        (profile / "idle.input").write_text("0\n" + "".join(
            f"{t} cross\n{t+3}\n" for t in range(420, 1320, 45)))

    for i, key in enumerate(sorted(files)):
        name = f"previous-{i}"
        play, _ = launch(root, data, name, "title", files, key, plugin_fixture=existing, field_frames=1800)
        log = (root / name / "run.log").read_text(errors="replace")
        require("Campaign suspended" not in log and "plugins: disabled" not in log, "Plugin fault")
        verify(root / name, [play])
    print(f"PASS previous ABI 1 binaries with both new examples across {len(files)} existing saves")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--distro", default="Ubuntu-24.04")
    parser.add_argument("--clang", default="clang")
    parser.add_argument("--previous", type=Path, help="Trusted R17.2 test_plugin_state output")
    parser.add_argument("--data", type=Path, help="Converted fixture data.zip")
    parser.add_argument("--saves", type=Path, help="Directory of copied JSON saves")
    args = parser.parse_args()
    if args.previous and not (args.data and args.saves):
        parser.error("--previous requires --data and --saves")
    build = args.build.resolve()
    root = Path(tempfile.mkdtemp(prefix="campaign-", dir=build))
    print(root, flush=True)
    source = REPO / "examples/native-plugins/field_ledger.c"
    dll = compile_dll(args, source, root / "field_ledger.dll")
    module = guest(args, root / "ledger_wasm.wasm", source)
    if args.previous:
        compatibility(root, args, dll, module)
    profile_words = [91, 92, 93, 94, 95, 96, 97, 98]
    old = root / "unaware"
    unaware = guest(args, root / "unaware.wasm", REPO / "tools/pc-build/fixtures/no_campaign.c")
    manifest(old, *(wasm(old, name, unaware, campaign_schema=3)
                    for name in ("field_ledger", "ledger_wasm")))
    for name, schema in (("v1", 1), ("v2", 2), ("off", 1), ("decline", 3)):
        folder = root / name
        options = dict(campaign_schema=schema, enabled=name != "off")
        manifest(folder, dict(install(folder, dll), **options),
                 dict(wasm(folder, "ledger_wasm", module), **options))
        (folder / STATE).write_text(json.dumps({"ledger_wasm": profile_words}))
    source = REPO / "tools/pc-build/fixtures/transaction_probe.c"
    dll = compile_dll(args, source, root / "transaction_probe.dll")
    module = guest(args, root / "transaction_probe.wasm", source)
    for pack in ("denied", "dll", "wasm"):
        folder = root / pack
        spec = wasm(folder, "transaction_probe", module) if pack == "wasm" else install(folder, dll)
        manifest(folder, dict(spec, campaign_schema=1, allow_inventory=pack != "denied",
                              allow_equipment=pack != "denied"))
    env = {k: v for k, v in os.environ.items() if not k.startswith(("DC2_", "KZ_"))}
    for key in ("LOCALAPPDATA", "APPDATA", "TEMP", "TMP"):
        (root / key).mkdir()
        env[key] = str(root / key)
    env.update(DC2_GAME_SRC=str(REPO / "game/src"), DC2_TEST_CAMPAIGN_PLUGINS=str(root))
    tests = "SaveSlotTest.GeoraModCampaignRoundTrip:NativeGame.GeoraModTransactions"
    log = invoke(root, [build / "darkchronicle_tests.exe", "--gtest_filter=" + tests],
                 env, "campaign.log", timeout=60)
    if "[  PASSED  ] 2 tests" not in log:
        raise RuntimeError(log[-800:])
    for name in ("v1", "v2", "off", "decline"):
        if json.loads((root / name / STATE).read_text())["ledger_wasm"] != profile_words:
            raise RuntimeError(f"{name} campaign leaked into profile")
    print("PASS legacy slot, save, autosave, disabled overwrite, migration, downgrade, bad records, isolation")
    print("PASS native and Wasm deferred bag and equipment commands, duplicate, denial, cancellation")


if __name__ == "__main__":
    main()
