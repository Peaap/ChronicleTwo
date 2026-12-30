import json
import tempfile
import unittest
import zipfile
from pathlib import Path
from unittest.mock import patch

from asset_database import compile_pack


class AssetDatabase(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.project = self.root / "project.json"
        self.output = self.root / "pack.zip"
        self.rows = [
            dict(id="demo.one", path="one", kind="data"),
            dict(id="demo.two", path="two", kind="data", dependencies=["demo.one"]),
            dict(id="demo.three", path="three", kind="data", dependencies=["demo.two"]),
            dict(id="demo.other", path="other", kind="data"),
        ]
        for row in self.rows:
            (self.root / row["path"]).write_bytes(b"x")

    def build(self):
        self.project.write_text(json.dumps(dict(schema_version=1, assets=self.rows)))
        return compile_pack(self.project, self.output)

    def test_transitive_invalidation_and_move(self):
        self.assertEqual(len(self.build()["built"]), 4)
        self.assertFalse(self.build()["published"])
        (self.root / "one").write_bytes(b"y")
        self.assertEqual(self.build()["built"], ["demo.one", "demo.two", "demo.three"])
        (self.root / "one").rename(self.root / "moved")
        self.rows[0]["path"] = "moved"
        self.rows.pop()
        self.assertEqual(self.build()["removed"], ["demo.other"])
        with zipfile.ZipFile(self.output) as pack:
            self.assertNotIn("one", pack.namelist())
            self.assertNotIn("other", pack.namelist())
            self.assertEqual(pack.read("moved"), b"y")

    def test_bad_dependencies_keep_previous_pack(self):
        self.build()
        before = self.output.read_bytes()
        for dep in ("demo.three", "missing"):
            self.rows[0]["dependencies"] = [dep]
            with self.assertRaises(ValueError):
                self.build()
            self.assertEqual(self.output.read_bytes(), before)

    def test_interrupted_publish_rolls_back(self):
        self.build()
        before = self.output.read_bytes()
        (self.root / "other").write_bytes(b"new")
        with patch("asset_database.os.replace", side_effect=PermissionError):
            with self.assertRaises(PermissionError):
                self.build()
        self.assertEqual(self.output.read_bytes(), before)
        self.assertEqual(self.build()["built"], ["demo.other"])
        self.output.write_bytes(b"truncated")
        self.assertTrue(self.build()["published"])
        self.assertTrue(zipfile.is_zipfile(self.output))

    def test_collisions_and_unsafe_paths(self):
        for path in ("../one", "C:/one", "con", "two", "TWO", "chronicle.mod.json"):
            self.rows[0]["path"] = path
            with self.assertRaises(ValueError):
                self.build()
        self.rows[0]["id"] = "demo.two"
        self.rows[0]["path"] = "one"
        with self.assertRaises(ValueError):
            self.build()

    def test_missing_npc_files_and_escape(self):
        self.rows = [dict(id="npc.demo", path="demo.gltf", kind="npc")]
        for uri in ("missing.bin", "../outside", "https://invalid", "one"):
            (self.root / "demo.gltf").write_text(json.dumps(dict(
                asset=dict(version="2.0"), meshes=[{}], buffers=[dict(uri=uri, byteLength=1)])))
            with self.assertRaises(ValueError):
                self.build()
            self.assertFalse(self.output.exists())


if __name__ == "__main__":
    unittest.main()
