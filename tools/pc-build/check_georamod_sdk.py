"""Check the local game against a trusted GeoraMod checkout without launching it."""
import argparse
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
HEADERS = ("chronicle_plugin.h", "georamod_wasm.h", "georamod_party.h", "georamod_audio.h",
           "georamod_state.h", "georamod_campaign.h")


def compare(host, public):
    # Git's autocrlf setting can differ between checkouts.
    if host.read_text(encoding="utf-8") != public.read_text(encoding="utf-8"):
        raise ValueError(f"SDK mismatch between {host} and {public}")


def check_events(header, source):
    # A static coverage check. Event delivery and payloads need runtime tests.
    enum = re.search(r"enum\s+ct_event_kind\s*\{([^}]+)\}", header)
    if not enum:
        raise ValueError("missing ct_event_kind")
    public = re.findall(r"\b(CT_\w+)\s*=\s*(\d+)", enum[1])
    ids = {name: int(number) for name, number in public}
    if not public or len(ids) != len(public) or len(set(ids.values())) != len(ids):
        raise ValueError("empty or duplicate public event names or IDs")
    for name, number in (("CT_MODE_BEGIN", 1000), ("CT_MODE_END", 1001)):
        if ids.pop(name, None) != number or not re.search(r"Send\(\s*Copy\(\s*\{\}\s*,\s*" + name + r"\s*\)", source):
            raise ValueError(f"missing or renumbered lifecycle event {name}")
    mapped = re.findall(r"case\s+events::Kind::(\w+)\s*:\s*return\s+(CT_\w+)\s*;", source)
    delivered = {name for _, name in mapped}
    if delivered != ids.keys() or len(mapped) != len(delivered):
        raise ValueError(f"duplicate or unmatched event mappings {sorted(delivered ^ ids.keys())}")
    return len(ids)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", type=Path, required=True, help="trusted checkout whose public CLI will run")
    sdk = parser.parse_args().sdk.resolve()
    for name in HEADERS:
        compare(ROOT / "game/include" / name, sdk / "include" / name)
    for name in ("field_journal.c", "field_journal.settings.json", "field_tone.c", "field_reader.c", "field_ledger.c"):
        compare(ROOT / "examples/native-plugins" / name, sdk / "examples" / name.split(".")[0] / name)
    count = check_events((sdk / "include/chronicle_plugin.h").read_text(encoding="utf-8"),
                         (ROOT / "game/src/platform/native_plugins.cpp").read_text(encoding="utf-8"))
    print(f"PASS {len(HEADERS)} headers, shared examples, {count} event mappings and two lifecycle events")

    # Bundled presets deliberately own overlapping rules. Validate each independently.
    packages = sorted(p for p in (ROOT / "game/official-mods").iterdir() if p.is_dir())
    if not packages:
        raise ValueError("no bundled packages found")
    for folder in packages:
        if not (folder / "chronicle.gameplay.json").is_file():
            raise ValueError(f"missing gameplay manifest in {folder}")
        subprocess.run([sys.executable, "-B", sdk / "tools/chronicle_mod.py", "check", folder],
                       check=True, timeout=30)
    print(f"PASS {len(packages)} bundled packages checked individually with the public SDK")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.SubprocessError) as exc:
        sys.exit(str(exc))
