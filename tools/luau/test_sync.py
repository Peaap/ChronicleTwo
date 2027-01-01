"""Regression checks for incremental script publication and ownership."""

import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

from tools.luau.sync import sync


class SyncTests(unittest.TestCase):
    """Exercise publication and Ninja ordering without compiling the game."""

    def test_parallel_nested_publication(self):
        """Concurrent creation of shared output directories preserves containment checks."""
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            sources = root / "sources"
            relatives = [f"dungeon/act_script/f{index:03}.flow" for index in range(256)]
            (sources / "dungeon/act_script").mkdir(parents=True)
            for relative in relatives:
                (sources / relative).write_text("return 1")
            expected = root / "expected"
            expected.write_text("\n".join(relatives))
            sync(sources, root / "scripts", expected, root / "manifest", 16)
            self.assertEqual(len(list((root / "scripts").rglob("*.flow"))), 256)

    def test_incremental_publication(self):
        """Unchanged files keep timestamps while edits and missing outputs are published."""
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            sources, scripts = root / "sources", root / "scripts"
            sources.mkdir()
            (sources / "a.flow").write_text("return 1")
            (sources / "b.flow").write_text("return 2")
            expected, manifest = root / "expected", root / "manifest"
            expected.write_text("a.flow\nb.flow\n")
            sync(sources, scripts, expected, manifest, 4)
            original = (scripts / "b.flow").stat().st_mtime_ns
            sync(sources, scripts, expected, manifest, 4)
            self.assertEqual((scripts / "b.flow").stat().st_mtime_ns, original)
            (sources / "a.flow").write_text("return 100")
            (scripts / "b.flow").unlink()
            def interrupted_copy(source, destination):
                Path(destination).write_text("partial")
                raise OSError("Interrupted publication")

            with patch("tools.luau.sync.shutil.copyfile", side_effect=interrupted_copy):
                with self.assertRaises(OSError):
                    sync(sources, scripts, expected, manifest, 4)
            self.assertFalse((scripts / "b.flow").exists())
            sync(sources, scripts, expected, manifest, 4)
            self.assertEqual((scripts / "a.flow").read_text(), "return 100")
            self.assertEqual((scripts / "b.flow").read_text(), "return 2")
            (scripts / "b.flow").write_text("edited")
            (scripts / "unowned.flow").write_text("unowned")
            expected.write_text("")
            sync(sources, scripts, expected, manifest, 4)
            self.assertFalse((scripts / "a.flow").exists())
            self.assertEqual((scripts / "b.flow").read_text(), "edited")
            self.assertTrue((scripts / "unowned.flow").exists())

    def test_legacy_ownership(self):
        """The previous CMake manifest still identifies safe obsolete-file removals."""
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            scripts = root / "scripts"
            scripts.mkdir()
            (scripts / "old.flow").write_bytes(b"obsolete")
            manifest, expected = root / "manifest", root / "expected"
            manifest.write_text(hashlib.sha256(b"obsolete").hexdigest() + " old.flow\n")
            expected.write_text("")
            sync(root / "sources", scripts, expected, manifest, 2)
            self.assertFalse((scripts / "old.flow").exists())
            self.assertEqual(json.loads(manifest.read_text()), {})

    def test_ninja_dependencies(self):
        """The actual CMake publisher repairs missing outputs and stays idle afterward."""
        repository = Path(__file__).resolve().parents[2]
        dependencies = repository / ".kazarov/windows/deps"
        cmake = shutil.which("cmake") or str(dependencies / "cmake/cmake-4.4.5-windows-x86_64/bin/cmake.exe")
        ninja = shutil.which("ninja") or str(dependencies / "ninja/ninja.exe")
        if not Path(cmake).is_file() or not Path(ninja).is_file():
            self.skipTest("CMake and Ninja are required")
        declarations = (repository / "game/cmake/sequences.cmake").read_text()
        publisher = declarations[declarations.index("set(seq_tool"):declarations.index("add_dependencies(darkchronicle")]
        with tempfile.TemporaryDirectory(prefix="chronicle ninja ") as directory:
            root = Path(directory)
            sources = root / "game/src/sequences"
            sources.mkdir(parents=True)
            shutil.copytree(repository / "tools/sequences", root / "tools/sequences")
            shutil.copytree(repository / "game/src/sequence", root / "game/src/sequence")
            source = sources / "a.flow"
            source.write_text("return 1")
            (root / "CMakeLists.txt").write_text(
                'cmake_minimum_required(VERSION 3.22)\nproject(sync LANGUAGES CXX)\n'
                f'set(Python3_EXECUTABLE "{Path(sys.executable).as_posix()}")\n'
                + publisher + '\nadd_custom_target(scripts ALL DEPENDS ct_sequences)\n'
            )
            build = root / "build"
            configure = [cmake, "-S", str(root), "-B", str(build), "-G", "Ninja", f"-DCMAKE_MAKE_PROGRAM={ninja}"]
            if sys.platform == "win32" and not any(shutil.which(tool) for tool in ("cl", "clang++", "g++")):
                # WSL users can have a standalone LLVM-MinGW install outside PATH.
                compiler = next((repository.parent / "ct-build-deps/llvm").glob("*/bin/clang++.exe"), None)
                if not compiler:
                    compiler = next(dependencies.glob("llvm/*/bin/clang++.exe"), None)
                if not compiler:
                    self.skipTest("The native sequence publisher requires a C++20 build compiler")
                configure.extend([f"-DCMAKE_CXX_COMPILER={compiler.as_posix()}", "-DCMAKE_EXE_LINKER_FLAGS=-static"])
            subprocess.run(configure, check=True)

            def run():
                result = subprocess.run([ninja, "-C", str(build)], capture_output=True, text=True)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                return result.stdout

            run()
            self.assertIn("no work to do", run())
            before = (build / "scripts/a.seq").read_bytes()
            source.write_text("return 100")
            run()
            self.assertNotEqual((build / "scripts/a.seq").read_bytes(), before)
            self.assertIn("no work to do", run())
            (build / "scripts/a.seq").unlink()
            run()
            self.assertTrue((build / "scripts/a.seq").exists())
            self.assertIn("no work to do", run())
            (sources / "b.flow").write_text("return 2")
            run()
            self.assertTrue((build / "scripts/b.seq").exists())
            (sources / "b.flow").unlink()
            run()
            self.assertFalse((build / "scripts/b.seq").exists())
            self.assertIn("no work to do", run())


if __name__ == "__main__":
    unittest.main()
