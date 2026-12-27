import hashlib
import tempfile
import unittest
from pathlib import Path

from scripts.release_notes import render


class ReleaseNotesTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.dist = Path(tmp.name)
        for suffix in ("windows-x64.zip", "linux-x86_64.tar.gz", "android.apk"):
            (self.dist / ("TailSON-1.2.3-" + suffix)).write_bytes(suffix.encode())

    def test_downloads_and_checksums(self):
        repo = "https://github.com/example/project"
        changes = "## [1.2.3] — title\n* New\n## [1.2.2]\n* Old"
        body, manifest = render("1.2.3", self.dist, changes, repo)
        self.assertIn("* New", body)
        self.assertNotIn("* Old", body)
        self.assertIn("<details>", body)
        self.assertEqual(len(manifest.splitlines()), 3)
        for p in self.dist.iterdir():
            digest = hashlib.sha256(p.read_bytes()).hexdigest()
            self.assertIn(f"{digest}  {p.name}\n", manifest)
            self.assertIn(digest, body)
            self.assertIn(f"{repo}/releases/download/v1.2.3/{p.name}", body)

    def test_missing_or_ambiguous_apk(self):
        apk = self.dist / "TailSON-1.2.3-android.apk"
        debug = self.dist / "TailSON-1.2.3-android-debug.apk"
        debug.write_bytes(b"debug")
        with self.assertRaises(ValueError):
            render("1.2.3", self.dist, "", "repo")
        apk.unlink()
        body, _ = render("1.2.3", self.dist, "", "repo")
        self.assertIn("Android (debug)", body)
        self.assertIn(debug.name, body)
        debug.unlink()
        with self.assertRaises(ValueError):
            render("1.2.3", self.dist, "", "repo")
