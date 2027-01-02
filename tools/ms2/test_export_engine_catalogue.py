"""Regression tests for the M2 engine catalogue export and validation corpus manifest.

Run with:
    python -m unittest discover -s tools/ms2 -p "test_*.py" -v

Standard library only; no engine build or map files are opened.
"""

import json
import os
import shutil
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

import export_engine_catalogue as export  # noqa: E402
import run_validation_corpus as corpus  # noqa: E402


class EngineCatalogueExportTests(unittest.TestCase):
    def setUp(self):
        self.catalogue = export.load_catalogue(ROOT)
        self.header, self.source = export.generate(self.catalogue)

    def test_generation_is_deterministic(self):
        header, source = export.generate(export.load_catalogue(ROOT))
        self.assertEqual(header, self.header)
        self.assertEqual(source, self.source)
        self.assertNotIn("\r", self.header)
        self.assertNotIn("\r", self.source)

    def test_generated_tables_match_catalogue_json(self):
        self.assertEqual(export.main(["--check", "--root", ROOT]), 0)

    def test_tables_contain_every_operation_enum_and_cap(self):
        cat = self.catalogue
        for kind, collection in (("Condition", "conditions"), ("Action", "actions"), ("Order", "orders")):
            for name in cat[collection]:
                expected = "Op_%s_%s" % (kind.lower(), export.c_ident(name))
                self.assertIn(expected, self.source, "missing table for %s %s" % (kind, name))
        for enum_name, values in cat["enums"].items():
            self.assertIn("EnumValues_%s[]" % export.c_ident(enum_name), self.source)
            for value in values:
                self.assertIn(export.c_string(value), self.source)
        for cap, value in cat["caps"].items():
            self.assertIn("{%s, %d}" % (export.c_string(cap), value), self.source)

    def test_generated_files_are_header_only_and_guarded(self):
        self.assertIn("#ifndef MS2_CATALOGUE_GENERATED_H", self.header)
        self.assertIn("#endif", self.header)
        self.assertNotIn("std::", self.header + self.source)

    def test_check_fails_when_generated_table_differs(self):
        temp = tempfile.mkdtemp(prefix="ms2-export-")
        try:
            os.makedirs(os.path.join(temp, "tools", "ms2"))
            os.makedirs(os.path.join(temp, "redalert"))
            shutil.copy(os.path.join(ROOT, "tools", "ms2", "catalogue.json"),
                        os.path.join(temp, "tools", "ms2", "catalogue.json"))
            self.assertEqual(export.main(["--root", temp]), 0)
            self.assertEqual(export.main(["--check", "--root", temp]), 0)
            source_path = os.path.join(temp, export.SOURCE_REL)
            with open(source_path, "r", encoding="utf-8") as handle:
                text = handle.read()
            with open(source_path, "w", encoding="utf-8", newline="\n") as handle:
                handle.write(text.replace("RegionOccupied", "RegionOccupiedX", 1))
            self.assertEqual(export.main(["--check", "--root", temp]), 1)
        finally:
            shutil.rmtree(temp, ignore_errors=True)

    def test_int_min_literal_does_not_narrow(self):
        self.assertNotIn("-2147483648,", self.source)


class ValidationCorpusManifestTests(unittest.TestCase):
    def setUp(self):
        with open(os.path.join(ROOT, "tests", "ms2", "manifest.json"), "r", encoding="utf-8") as handle:
            self.manifest = json.load(handle)
        self.files = {entry["file"] for entry in self.manifest["fixtures"]}

    def test_every_fixture_file_exists_and_is_listed(self):
        base = os.path.join(ROOT, "tests", "ms2")
        on_disk = set()
        for folder in ("positive", "negative", "warnings", "legacy"):
            directory = os.path.join(base, folder)
            for name in os.listdir(directory):
                if name.lower().endswith(".ini"):
                    on_disk.add("%s/%s" % (folder, name))
        self.assertEqual(on_disk, self.files)

    def test_manifest_covers_every_error_and_warning_class(self):
        failures = []
        corpus.check_classes(self.manifest, failures)
        self.assertEqual(failures, [])

    def test_each_positive_example_and_class_has_a_fixture(self):
        positives = [e for e in self.manifest["fixtures"] if "positive" in e.get("classes", [])]
        self.assertGreaterEqual(len(positives), 4)
        self.assertTrue(any(e["file"].endswith("bridgehead.ini") for e in positives))
        for entry in self.manifest["fixtures"]:
            for diag in entry["diagnostics"]:
                self.assertIn(diag["severity"], ("error", "warning"))
                self.assertTrue(diag["section"])
                self.assertTrue(diag["reason"])
                if entry["exit"] == 1:
                    self.assertEqual(diag["severity"], "error")

    def test_unresolved_region_fixture_shape(self):
        entry = next(e for e in self.manifest["fixtures"] if e["file"] == "negative/unresolved_region.ini")
        self.assertEqual(entry["exit"], 1)
        self.assertEqual(len(entry["diagnostics"]), 1)
        diag = entry["diagnostics"][0]
        self.assertEqual(diag["severity"], "error")
        self.assertEqual(diag["section"], "MS2.Rule.BeachContact")
        self.assertEqual(diag["key"], "Condition.1.Region")
        self.assertIn("Beach2", diag["reason"])

    def test_legacy_fixtures_expect_no_diagnostics(self):
        legacy = [e for e in self.manifest["fixtures"] if e.get("legacy")]
        self.assertGreaterEqual(len(legacy), 1)
        for entry in legacy:
            self.assertEqual(entry["exit"], 0)
            self.assertEqual(entry["diagnostics"], [])
        self.assertEqual(self.manifest.get("legacyWarningBaseline"), [])

    def test_launch_flags_are_complete(self):
        for flag in corpus.DEFAULT_FLAGS:
            self.assertIn(flag, self.manifest["launchFlags"])

    def test_diagnostic_line_parser(self):
        output = ("DEBUG: noise\n"
                  "map.ini: error: MS2.Rule.BeachContact/Condition.1.Region: unresolved region 'Beach2'\n"
                  "map.ini: warning: MS2.Timers/Clock: visible timer 'Clock' has no display support\n"
                  "map.ini: MS2 validation failed: 1 error(s), 1 warning(s)\n")
        parsed = corpus.parse_diagnostics(output)
        self.assertEqual(len(parsed), 2)
        self.assertEqual(parsed[0], {"severity": "error", "section": "MS2.Rule.BeachContact",
                                     "key": "Condition.1.Region", "reason": "unresolved region 'Beach2'"})
        self.assertEqual(parsed[1]["section"], "MS2.Timers")
        self.assertEqual(parsed[1]["key"], "Clock")


if __name__ == "__main__":
    unittest.main()
