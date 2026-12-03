import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT))

from evaluation.evaluate import normalize_token, evaluate_image


def item(text, status="recognized", paddle="", qwen=""):
    return {"status": status, "cleaned_text": text,
            "paddle_raw": {"text": paddle}, "qwen_raw": {"text": qwen}}


class NormalizeTest(unittest.TestCase):
    def test_superscript_and_spaces(self):
        self.assertEqual(normalize_token("qa²"), "qa2")
        self.assertEqual(normalize_token("2 kN/m"), "2kn/m")
        self.assertEqual(normalize_token("M_c=qa²"), "mc=qa2")
        self.assertEqual(normalize_token("Figure 5.3(a)"), "figure53(a)")
        self.assertEqual(normalize_token("40 kN"), "40kn")

    def test_fullwidth(self):
        self.assertEqual(normalize_token("f）"), "f)")


class EvaluateTest(unittest.TestCase):
    def test_multiset_three_a(self):
        items = [item("a"), item("a"), item("a")]
        m = evaluate_image(items, ["a", "a", "a"])
        self.assertEqual(m["confident_found"], 3)
        self.assertEqual(m["missed"], 0)

    def test_review_found_via_paddle_raw(self):
        items = [item("r)", status="review_needed", paddle="f）", qwen="r)")]
        m = evaluate_image(items, ["f)"])
        self.assertEqual(m["review_found"], 1)
        self.assertEqual(m["missed"], 0)

    def test_miss(self):
        items = [item("3a")]
        m = evaluate_image(items, ["2a"])
        self.assertEqual(m["missed"], 1)


if __name__ == "__main__":
    unittest.main()
