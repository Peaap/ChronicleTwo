# Claude Code guide

Follow the shared contributor rules in AGENTS.md. They apply to every agent working in this repo, including Codex.

@AGENTS.md

## Current work

The ray-traced GI project (RTGI) is mid-flight. Read [docs/rtgi/HANDOFF.md](docs/rtgi/HANDOFF.md) before doing any GI work. It has the project state, decisions already made, open issues, and the next tasks.

## Working alongside Codex

Codex also works in this repo. To avoid conflicts:

- Run `git status` (in this repo and in `tools/kazarov`) before editing, and don't touch files with uncommitted changes you didn't make.
- Don't edit the same files Codex is working on at the same time. Ask the user if unsure.
- Hand off through files: task briefs go in `docs/rtgi/`, reports and captures go in `../outputs/rtgi-<task>/`.
