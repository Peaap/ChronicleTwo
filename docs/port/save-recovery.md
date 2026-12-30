# Phase 23 — Windows campaign save recovery

The client still opens the usual JSON filenames in the profile's
`saves/saves/` directory. These changes apply to manual campaign
slots, secondary-card imports, New Game Plus slots and the dedicated
autosave. They do not change photo albums, launcher configuration or
the format of the original retail image.

## Find the right generation

| Location relative to the profile | Purpose |
| --- | --- |
| `saves/saves/<slot>.json` | Current published campaign |
| `saves/save-recovery/<slot>.json` | Most recent verified previous generation, initialized from the first write |
| `saves/save-recovery/<slot>.json.pending` | Complete staged candidate awaiting publication |
| `saves/before-progress-v1/<slot>.json` | Original bytes preserved by the first overwrite, never rotated |

If a primary is truncated or fails its checksum, the game tries the recovery
copy. It validates the entire document and logs the fallback. Check the
location, play time and progress before saving again. Progress since that
generation may be absent. Loading the fallback leaves the damaged file in
place. Copy the whole profile elsewhere before attempting manual repairs.
A normal backup on its own never brings back an intentionally deleted slot.

The first-overwrite archive can be older than the rolling copy, or can
contain a damaged original. Keep separate backups on another device.
All local copies share the same disk.

## Format and compatibility

The outer schema stays at version 1. New saves record separate revisions
for header, game state, towns and optional spawn in `section_versions`.
The existing progression revision and individual mod versions remain
independent. Older documents acquire the v1 section layout and any
missing empty progression object in memory, after checksum verification.
Ordinary loading does not rewrite legacy JSON. Moving a legacy card entry
into the PC catalog still follows the existing import procedure.

Unknown section names or future revisions are rejected. An unavailable
module keeps its opaque progression data. Invalid inventory references
are rejected when the content registry is loaded. An unsupported revision
or missing item definition does not trigger automatic rollback. Hand-edited
legacy primaries without checksums remain readable. Recovery copies and
pending candidates must carry a valid checksum.

## Commit and restart

1. Serialize and validate the inventory. Acquire an exclusive Windows
   handle for the slot. Windows releases the lock on process exit.
2. Preserve the first original and rotate only a readable, validated
   generation into recovery. Protect a first save with its own copy.
3. Use Kazarov's exclusive temporary-file writer, file flush and
   write-through rename to create the pending file. Read it back,
   validate its checksum and contents and compare the serialized bytes.
4. Move the pending file to the primary with write-through. New slots
   forbid replacement. Invalidate the cached slot header.
5. On scanning, prefer an intact primary. If the primary is absent,
   publish a verified pending generation without replacing a competing
   file. Keep an unusable candidate and reserve its manual slot number
   so other slots can still be saved. Ignore unrelated temporary files.

Recovery is per whole document. It never merges rewards, inventory,
spawn data or progression across two generations. A cancelled or
interrupted operation can lose changes that were never published.
Windows write-through cannot guarantee physical durability on every
USB controller or repair a failed disk.

## Reproduce the isolated tests

Use a staged Windows test executable, a data directory and a directory
of copied campaign JSON files. Choose an output directory outside the
profile and fixture directory.

```powershell
python -B tools/backend_suites.py $testExe --data $data --out $results --fixtures $copies --suites save campaign
python -B tools/save_interruptions.py $testExe --data $data --out $results
```

The interruption tool launches only the dedicated test worker. It kills
the writer at a named checkpoint, starts a second process, verifies the
counter, money and progression together, and checks a subsequent write.
The ordinary suite excludes this worker so a regular test run never
terminates its own process.

| Fault injected for both manual and automatic slots | Expected restart |
| --- | --- |
| Stop after protecting the original | Original |
| Stop after validating the pending replacement | Original |
| Stop after publishing the replacement | Replacement |
| Stop after preparing a first save | Recover pending first save |
| Stop after preparing a replacement and displace the primary | Recover pending replacement |

These tests simulate interruption and lost filesystem state. They do not
power down hardware or test a drive's behavior when it loses power.

## Verification in the isolated Windows build

The save and campaign suites passed 109 and 65 tests respectively.
The dedicated worker passed all ten shutdown and restart cases above.
The fixture set contained 17 older JSON files and five recent profile
copies. Each went through campaign load, publication, reload, deliberate
half-file truncation and recovery. The recovered document matched the
canonical pre-truncation data. The input fixtures remained byte-identical.
Separate tests covered absent module state, unavailable equipment, blocked
writes, slot reuse, invalid recovery checksums and newer section revisions.
