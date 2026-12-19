"""The translation key checker reports keys by the generator's missing/extra rule."""
import contextlib
import io
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
from gen_i18n import find_extra_keys, find_missing_keys
import check_translation_keys as checker


class MissingKeysRuleTest(unittest.TestCase):
    def test_absent_and_blank_keys_are_missing(self):
        english = {"_bcp47": "en", "STR_A": "A", "STR_B": "B", "STR_C": "C"}
        lang = {"_bcp47": "es", "STR_A": "a", "STR_B": "  "}
        self.assertEqual(find_missing_keys(english, lang), ["STR_B", "STR_C"])

    def test_extra_keys_ignore_metadata(self):
        english = {"_bcp47": "en", "STR_A": "A"}
        lang = {"_bcp47": "es", "STR_A": "a", "STR_OLD": "x"}
        self.assertEqual(find_extra_keys(english, lang), ["STR_OLD"])


class TranslationKeyCheckerTest(unittest.TestCase):
    def _write_pair(self, directory, spanish_text):
        Path(directory, "english.yaml").write_text(
            '_language_name: "English"\n_language_code: "EN"\n_order: "0"\n_bcp47: "en"\n'
            'STR_A: "A"\nSTR_B: "B"\n',
            encoding="utf-8",
        )
        Path(directory, "spanish.yaml").write_text(
            '_language_name: "Espanol"\n_language_code: "ES"\n_order: "1"\n_bcp47: "es"\n' + spanish_text,
            encoding="utf-8",
        )

    def _run(self, argv):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            code = checker.main(argv)
        return code, out.getvalue()

    def test_complete_language_prints_nothing_and_exits_zero(self):
        with tempfile.TemporaryDirectory() as d:
            self._write_pair(d, 'STR_A: "a"\nSTR_B: "b"\n')
            self.assertEqual(self._run(["spanish", "--dir", d]), (0, ""))

    def test_missing_and_extra_keys_are_listed(self):
        with tempfile.TemporaryDirectory() as d:
            self._write_pair(d, 'STR_A: "a"\nSTR_OLD: "x"\n')
            code, out = self._run(["spanish", "--dir", d])
            self.assertEqual(code, 0)
            self.assertIn("STR_B", out)
            self.assertIn("STR_OLD", out)
            self.assertNotIn("STR_A", out)


if __name__ == "__main__":
    unittest.main()
