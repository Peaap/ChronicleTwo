"""Provision the optional Windows x64 SDK from Discord's developer download."""
from hashlib import sha256
from pathlib import Path
import sys
from zipfile import ZipFile

files = {
    "include/cdiscord.h": "70b26b89ce0d7708e63ed05f9900de0f1e419fcae940884c1e01c34d0ac076a2",
    "bin/release/discord_partner_sdk.dll": "96844824070e933c4c5da5a61eda2c9e647877a2ef6eea95f2acac06236730f2",
    "License-Notices.txt": "e8afa66340c225431e69768543cc34a7240f3494a9d759189fe118620ea8eebf",
}
dest = Path(__file__).resolve().parents[2] / "game/local-discord"
with ZipFile(sys.argv[1]) as archive:
    contents = {}
    for name, digest in files.items():
        data = archive.read("discord_social_sdk/" + name)
        if sha256(data).hexdigest() != digest:
            raise SystemExit(f"Expected Discord Social SDK 1.11.25943 x64 release: {name} differs")
        contents[Path(name).name] = data

dest.mkdir(exist_ok=True)
for name, data in contents.items():
    (dest / name).write_bytes(data)
print(f"Discord Social SDK 1.11.25943 ready at {dest}")
