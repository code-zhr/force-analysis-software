"""Real C++ subprocess contract checks; OCR records here are synthetic fixtures."""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

ARGS = None


class CliBridgeTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix="rod-cli-")
        self.addCleanup(self.temp.cleanup)
        self.work = Path(self.temp.name)
        self.image = self.work / "结构 image with spaces.jpg"
        shutil.copyfile(ARGS.root / "ImageRecognition/samples/sample_01_simply_supported.jpg", self.image)
        self.ocr = self.work / "ocr evidence.json"
        self.output = self.work / "geometry output.json"
        self.record = {
            "app": "test fixture, not real inference",
            "source_sha256": hashlib.sha256(self.image.read_bytes()).hexdigest(),
            "image_size": {"width": 249, "height": 146},
            "items": [
                {"region_id": "test-accepted", "status": "recognized", "cleaned_text": "q",
                 "bbox_xyxy": [105, 5, 115, 15], "paddle_raw": {"text": "q", "score": 0.95}},
                {"region_id": "test-disputed", "status": "review_needed", "cleaned_text": "qa²",
                 "bbox_xyxy": [50, 40, 65, 52], "paddle_raw": {"text": "qa", "score": 0.4},
                 "qwen_raw": {"text": "qa²"}},
            ],
        }

    def run_cli(self, output=None):
        self.ocr.write_text(json.dumps(self.record, ensure_ascii=False), encoding="utf-8")
        return subprocess.run([str(ARGS.cli), str(self.image), "--output", str(output or self.output),
                               "--ocr-json", str(self.ocr)], capture_output=True, timeout=30)

    def test_external_ocr_enters_real_geometry_pipeline_without_promoting_disputes(self):
        result = self.run_cli()
        self.assertEqual(result.returncode, 0, result.stderr.decode("utf-8", errors="replace"))
        data = json.loads(self.output.read_text(encoding="utf-8"))
        self.assertEqual(data["v03_ocr_evidence"], self.record)
        self.assertTrue(data["model_draft"]["beam_found"])
        self.assertEqual(len(data["ocr_analysis"]["text_candidates"]), 1)

    def test_wrong_image_hash_cannot_be_reused(self):
        self.record["source_sha256"] = "0" * 64
        self.assertNotEqual(self.run_cli().returncode, 0)
        self.assertFalse(self.output.exists())

    def test_wrong_dimensions_cannot_be_reused(self):
        self.record["image_size"]["width"] += 1
        self.assertNotEqual(self.run_cli().returncode, 0)
        self.assertFalse(self.output.exists())

    def test_invalid_boxes_fail_before_writing_output(self):
        self.record["items"][0]["bbox_xyxy"][2] = 999
        self.assertNotEqual(self.run_cli().returncode, 0)
        self.assertFalse(self.output.exists())

    def test_external_evidence_cannot_be_overwritten(self):
        result = self.run_cli(self.ocr)
        self.assertEqual(result.returncode, 2)
        self.assertEqual(json.loads(self.ocr.read_text(encoding="utf-8")), self.record)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", type=Path, required=True)
    parser.add_argument("--cli", type=Path, required=True)
    ARGS = parser.parse_args()
    ARGS.root, ARGS.cli = ARGS.root.resolve(), ARGS.cli.resolve()
    unittest.main(argv=[sys.argv[0]], verbosity=2)
