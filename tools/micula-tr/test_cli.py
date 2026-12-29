"""Black-box tests for the host tool. All writes stay in a temporary directory."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

TOOL = Path(sys.argv.pop(1)).resolve()
ROOT = Path(__file__).resolve().parents[2]


class Workflow(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.dir = Path(temp.name) / "翻译 项目"
        self.dir.mkdir()
        self.save("base.lang", r'''{ "a", L"Hello {0}, {1}" },
{ "b", L"One\0" L"Two\0" },
{ "c", L"{{quote}} \"line\"\n" },
''')
        self.save("app.cpp", r'''// "ignored"_tr
auto a = "a"_tr(x, y);
auto s = R"x("raw"_tr)x";
/* "ignored"_tr */ auto b = "b"_tr[0]; // tr: 目标列表
auto n = 1'000;
auto c = "a"_tr(x, y);
auto k = "other"_trailing;
constexpr auto operator""_tr(const char *, size_t);
''')

    def save(self, name, content):
        (self.dir / name).write_bytes(content.encode("utf-8"))

    def call(self, *args, ok=True):
        result = subprocess.run([TOOL, *args], cwd=self.dir, capture_output=True, encoding="utf8")
        self.assertEqual(result.returncode == 0, ok, result.stderr + result.stdout)
        return result.stdout if ok else result.stderr

    def test_extract(self):
        rows = [json.loads(line) for line in self.call("extract", self.dir).splitlines()]
        self.assertEqual([row["id"] for row in rows], ["a", "b"])
        self.assertEqual(len(rows[0]["locations"]), 2)
        self.assertTrue(rows[0]["locations"][1].endswith("app.cpp:6"))
        self.assertEqual(self.call("extract", ".", "--base", "base.lang"), "")
        self.save("new.cpp", 'auto t="missing"_tr;')
        self.assertIn("new.cpp:1", self.call("check", "base.lang", "--source", ".", ok=False))

    def test_roundtrip(self):
        target = "中文.lang"
        prefix = '\ufeff// Keep this\r\n{ "a", L"{1}, {0}" }, // 已校对\r\n'
        self.save(target, prefix)
        self.call("sync", "base.lang", target)
        self.assertEqual((self.dir / target).read_bytes(), prefix.encode())
        self.call("sync", "base.lang", target, "--write")
        self.assertIn("applied 0", self.call("sync", "base.lang", target, "--write"))
        self.assertIn("pending b", self.call("check", "base.lang", target, ok=False))
        pending = [json.loads(x) for x in self.call("export", "base.lang", target,
                                                    "--source", "app.cpp").splitlines()]
        self.assertEqual([v["id"] for v in pending], ["b", "c"])
        self.assertEqual(pending[0]["source"], "One\0Two\0")
        self.assertEqual(pending[0]["notes"], ["目标列表"])
        self.assertEqual(pending[0]["locations"], ["app.cpp:4"])
        self.save("patch.lang", r'''{ "b", L"一\0二\0" },
{ "c", L"{{引号}} \"行\"\n" },''')
        self.call("import", "base.lang", target, "patch.lang", "--write")
        self.call("check", "base.lang", target, "--source", ".")
        self.assertTrue((self.dir / target).read_bytes().startswith(prefix.encode()))
        self.assertEqual(self.call("export", "base.lang", target), "")
        self.save("old.lang", '{ "a", L"旧文案" },')
        rows = self.call("export", "base.lang", target, "--previous", "old.lang").splitlines()
        self.assertEqual(json.loads(rows[0])["previous"], "旧文案")

    def test_reject_partial_changes(self):
        self.save("target.lang", '{ "a", L"{1} {0}" }')
        original = (self.dir / "target.lang").read_bytes()
        for bad in ['{ "a", L"{0}" }', '{ "a", L"{0} {1}" }', '{ "invalid", L"X" }',
                    '{ "b", L"One" }', r'{ "b", L"A\0B\0C" }', '{ "a", L"{2" }',
                    '{ "a", L"{0}" }, { "a", L"{0}" }', '#include "foreign.h"']:
            self.save("patch.lang", '{ "c", L"Valid" },\n' + bad)
            self.call("import", "base.lang", "target.lang", "patch.lang", "--write", ok=False)
            self.assertEqual((self.dir / "target.lang").read_bytes(), original)
        self.save("patch.lang", '{ "a", L"{0} + {1}" }')
        self.call("import", "base.lang", "target.lang", "patch.lang", "--write", "--replace")
        self.assertIn("{0} + {1}", (self.dir / "target.lang").read_text())
        self.call("sync", "base.lang", "base.lang", "--write", ok=False)
        self.call("sync", "base.lang", "app.cpp", "--write", ok=False)

    def test_created_catalog(self):
        self.call("sync", "base.lang", "new.lang", "--write")
        path = self.dir / "new.lang"
        data = path.read_bytes().replace(b"/*micula:pending*/", b"/*micula:pending*/   ")
        path.write_bytes(data)
        self.assertIn("pending a", self.call("check", "base.lang", "new.lang", ok=False))
        self.call("import", "base.lang", "new.lang", "base.lang", "--write")
        self.call("check", "base.lang", "new.lang")
        self.assertEqual(self.call("export", "base.lang", "new.lang"), "")

    def test_project(self):
        self.save("target.lang", '{ "a", L"你好 {0}, {1}" },\n{ "b", L"一\\0二\\0" },\n{ "c", L"{{引号}}" },\n')
        self.call("check", "base.lang", "target.lang", "--source", ".")
        self.call("extract", ROOT / "include/micula")


if __name__ == "__main__":
    unittest.main()
