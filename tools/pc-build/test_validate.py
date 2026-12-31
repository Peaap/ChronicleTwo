"""Portable checks for the local selector. No WSL build or user profile needed."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

import validate as v


class Selection(unittest.TestCase):
    def setUp(self):
        self.ui = "game/src/tests/game_menu_layout_test.cpp"
        self.other = "game/src/tests/other_test.cpp"
        self.graph = {self.ui: [], self.other: ["game/src/ui/menu_layout.hpp"]}

    def selected(self, *paths):
        return v.affected(paths, self.graph, set(self.graph))[0]

    def test_implementation_adds_companion_header_consumers(self):
        self.assertEqual(self.selected("game/src/ui/menu_layout.cpp"), set(self.graph))
        self.assertEqual(self.selected("game/src/ui/menu_layout.hpp"), set(self.graph))

    def test_test_only_and_docs(self):
        self.assertEqual(self.selected("README.md", self.other), {self.other})
        self.assertTrue(v.docs_only({"docs/port/README.md", "CHANGELOG.md"}))
        self.assertFalse(v.docs_only({"docs/port/examples/dockyard/chronicle.gameplay.json"}))

    def test_conservative_fallback(self):
        for p in ("game/src/save_slots.cpp", "game/src/menu_save.cpp", "CMakeLists.txt",
                  "game/src/new_system.hpp", "game/src/tests/deleted.cpp",
                  "game/src/ui/unrelated.json", "tools/kazarov/src/cpp/test.cpp"):
            self.assertIsNone(self.selected(self.ui, p), p)
        self.assertIsNone(v.affected({self.ui}, {}, {self.ui})[0])

    def test_git_includes_staged_untracked_and_both_sides_of_rename(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            def run(*args):
                subprocess.run(["git", *args], check=True, cwd=root)
            run("init", "-q")
            (root / "old").write_text("first")
            (root / "tracked").write_text("first")
            run("add", ".")
            run("-c", "user.email=test@example.org", "-c", "user.name=Test",
                "-c", "commit.gpgSign=false", "commit", "-qm", "baseline")
            run("mv", "old", "renamed")
            (root / "tracked").write_text("next")
            (root / "new").write_text("new")
            self.assertEqual(v.edits(root, "HEAD"), {"old", "renamed", "tracked", "new"})

    def test_push_uses_exact_remote_tip_and_ignores_tags(self):
        self.assertIsNone(v.push_base(["HEAD abc refs/tags/archive/test 000"]))
        self.assertIsNone(v.push_base(["(delete) 000 refs/heads/windows-native abc"]))
        with patch.object(v, "git", return_value="abc"), patch.object(v, "changed", return_value=set()):
            self.assertEqual(v.push_base(["HEAD abc refs/heads/windows-native def"]), "def")
            with self.assertRaises(RuntimeError):
                v.push_base(["HEAD other refs/heads/windows-native def"])

    def test_player_environment_does_not_leak(self):
        with patch.dict(os.environ, {"DC2_DATA": "game", "DC2_SAVE": "player", "GTEST_FILTER": "*"}):
            env = v.isolated_env()
            self.assertNotIn("DC2_DATA", env)
            self.assertNotIn("GTEST_FILTER", env)
            self.assertTrue(Path(env["DC2_SAVE"]).is_relative_to(v.STAGE))
            self.assertTrue(Path(env["LOCALAPPDATA"]).is_relative_to(v.STAGE))


if __name__ == "__main__":
    unittest.main()
