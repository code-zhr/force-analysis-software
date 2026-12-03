from __future__ import annotations

import contextlib
import hashlib
import io
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import recognize_one


class FakePipeline:
    config = {"ollama_url": "http://127.0.0.1:11434", "ollama_model": "qwen3-vl:2b-instruct"}

    def __init__(self, _config):
        self.config = dict(type(self).config)

    def run(self, image, work):
        return {"summary": {"recognition_error": 0}, "items": [], "image": str(image)}


class SingleImageBridgeTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.image = self.root / "original image.png"
        self.image.write_bytes(b"source bytes for wrapper-only test")
        self.output = self.root / "one result.json"

    def run_bridge(self, extra=None, pipeline=FakePipeline):
        with patch("models.ocr_pipeline.V03Pipeline", pipeline), contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
            return recognize_one.main(["--image", str(self.image), "--output", str(self.output)] + (extra or []))

    def test_single_image_hash_and_atomic_json(self):
        self.assertEqual(self.run_bridge(), 0)
        record = json.loads(self.output.read_text(encoding="utf-8"))
        self.assertEqual(record["source_sha256"], hashlib.sha256(self.image.read_bytes()).hexdigest())

    def test_input_cannot_be_overwritten(self):
        before = self.image.read_bytes()
        self.assertEqual(self.run_bridge(["--output", str(self.image)]), 1)
        self.assertEqual(self.image.read_bytes(), before)

    def test_remote_endpoint_is_rejected(self):
        class Remote(FakePipeline):
            config = {"ollama_url": "https://example.invalid", "ollama_model": "qwen3-vl:2b-instruct"}
        self.assertEqual(self.run_bridge(pipeline=Remote), 1)
        self.assertFalse(self.output.exists())

    def test_check_returns_nonzero_for_missing_runtime(self):
        with patch("run_v03.check_runtime", return_value=(None, ["missing runtime"])):
            self.assertEqual(self.run_bridge(["--check"]), 2)

    def test_per_region_backend_errors_are_not_success(self):
        class Errors(FakePipeline):
            def run(self, image, work):
                return {"summary": {"recognition_error": 2}, "items": []}
        self.assertEqual(self.run_bridge(pipeline=Errors), 1)
        self.assertTrue(self.output.is_file())


if __name__ == "__main__":
    unittest.main()
