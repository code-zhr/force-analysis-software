"""Runtime regressions; all OCR backends are simulated, never downloaded."""

import contextlib
import io
import json
import tempfile
import unittest
import zipfile
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import Mock, patch

import numpy as np
from PIL import Image, ImageDraw

import run_v03
from evaluation.evaluate import evaluate_image
from models.detection_postprocess import split_wide_boxes
from models.ocr_pipeline import V03Pipeline, clean_response
from models.paddle_text_detector import draw_detection_overlay
from models.paddle_text_recognizer import PaddleTextRecognizer, RecognitionError


def make_box():
    return {
        "id": 1, "bbox_xyxy": [10, 12, 40, 24],
        "bbox_1000": [100, 200, 400, 400], "score": 0.99,
        "polygon_px": [[10, 12], [40, 12], [40, 24], [10, 24]],
    }


class PipelineRegressionTest(unittest.TestCase):
    def setUp(self):
        self.pipeline = V03Pipeline()

    def test_signed_text_is_preserved(self):
        for text in ("-F", "-0.5F", "−M", "-qa²"):
            with self.subTest(text=text):
                self.assertEqual(clean_response(text), text)

    def test_no_qwen_does_not_accept_uncertain_or_empty_text(self):
        for text, score, expected in (
            ("A", 0.99, "recognized"), ("A", 0.1, "review_needed"),
            ("", None, "unreadable_or_nontext"), ("→", 0.99, "non_text"),
            ("$q^{}$", 0.99, "review_needed"), ("qa²", 0.99, "review_needed"),
        ):
            with self.subTest(text=text):
                self.assertEqual(self.pipeline._reconcile(text, score, None)["status"], expected)

    def test_configured_math_marker_triggers_cross_check(self):
        self.assertTrue(self.pipeline._needs_qwen("qa²", 0.99))
        self.pipeline.config["recognition"]["math_markers"] = ["!"]
        self.assertTrue(self.pipeline._needs_qwen("F!", 0.99))
        self.assertFalse(self.pipeline._needs_qwen("qa²", 0.99))
        self.pipeline.config["recognition"]["use_qwen"] = False
        self.assertFalse(self.pipeline._needs_qwen("F!", 0.1))

    def test_graphic_disagreement_requires_review(self):
        outcome = self.pipeline._reconcile("A", 0.2, {"text": "○", "error": None})
        self.assertEqual(outcome["status"], "review_needed")

    def test_raw_qwen_answer_is_retained(self):
        raw = '```text\n-F\n```'
        self.pipeline._ollama = SimpleNamespace(chat=Mock(return_value={"content": raw, "total_seconds": 1}))
        result = self.pipeline._qwen_recognize(Path("not_read_by_mock.png"))
        self.assertEqual(result["text"], raw)
        self.assertEqual(self.pipeline._reconcile("", None, result)["cleaned_text"], "-F")

    def test_backend_failures_are_not_reported_as_no_text(self):
        self.pipeline._recognizer = SimpleNamespace(recognize=Mock(side_effect=RecognitionError("rec offline")))
        self.pipeline._qwen_recognize = Mock(return_value={"text": "", "error": "qwen offline"})
        with tempfile.TemporaryDirectory() as temp:
            item = self.pipeline.recognize_region(Image.new("RGB", (100, 60), "white"), make_box(), Path(temp))
        self.assertEqual(item["status"], "recognition_error")
        self.assertEqual(item["paddle_raw"]["error"], "rec offline")
        self.assertEqual(item["qwen_raw"]["error"], "qwen offline")

    def test_primary_backend_failure_with_qwen_disabled_is_error(self):
        self.pipeline.config["recognition"]["use_qwen"] = False
        self.pipeline._recognizer = SimpleNamespace(recognize=Mock(side_effect=RecognitionError("rec offline")))
        with tempfile.TemporaryDirectory() as temp:
            item = self.pipeline.recognize_region(Image.new("RGB", (100, 60)), make_box(), Path(temp))
        self.assertEqual(item["status"], "recognition_error")

    def test_numpy_detection_result_is_supported(self):
        raw = {"res": {
            "dt_polys": np.array([[[10, 12], [40, 12], [40, 24], [10, 24]]]),
            "dt_scores": np.array([0.99]),
        }}
        self.pipeline._detector = SimpleNamespace(predict=Mock(return_value=[SimpleNamespace(json=raw)]))
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "source.png"
            Image.new("RGB", (100, 60)).save(path)
            result = self.pipeline.detect(path)
        self.assertEqual(result["boxes"][0]["bbox_xyxy"], [10, 12, 40, 24])

    def test_upscaled_coordinates_and_temp_cleanup(self):
        self.pipeline.config["detector"]["pre_scale"] = {"enabled": True, "min_long_side": 200, "max_scale": 2}
        sources = []

        def predict(source, batch_size=1):
            sources.append(Path(source))
            self.assertTrue(Path(source).is_file())
            with Image.open(source) as image:
                self.assertEqual(image.size, (200, 120))
            return [{"dt_polys": [[[20, 24], [80, 24], [80, 48], [20, 48]]], "dt_scores": [0.99]}]

        self.pipeline._detector = SimpleNamespace(predict=predict)
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "source.png"
            Image.new("RGB", (100, 60)).save(path)
            result = self.pipeline.detect(path)
            self.assertEqual(result["boxes"][0]["bbox_xyxy"], [10, 12, 40, 24])
            self.assertFalse(sources[0].exists())

    def test_distinct_images_keep_distinct_crops(self):
        detection = {"boxes": [make_box()], "raw_region_count": 1,
                     "image_size": {"width": 100, "height": 60},
                     "detector_elapsed_seconds": 0, "detector_scale": 1}
        self.pipeline._recognizer = SimpleNamespace(recognize=Mock(return_value={"text": "A", "score": 0.99}))
        with tempfile.TemporaryDirectory() as temp, patch.object(self.pipeline, "detect", return_value=detection):
            root = Path(temp)
            first, second = root / "first.png", root / "second.png"
            Image.new("RGB", (100, 60), "black").save(first)
            Image.new("RGB", (100, 60), "red").save(second)
            record_a = self.pipeline.run(first, root / "out", run_id="batch")
            crop_a = Path(record_a["items"][0]["crop_file"])
            saved_bytes = crop_a.read_bytes()
            record_b = self.pipeline.run(second, root / "out", run_id="batch")
            self.assertNotEqual(str(crop_a), record_b["items"][0]["crop_file"])
            self.assertEqual(crop_a.read_bytes(), saved_bytes)

    def test_invalid_config_is_reported(self):
        values = ("{broken", "[]", '{"recognition":null}',
                  '{"recognition":{"use_qwen":"false"}}',
                  '{"recognition":{"paddle_low_confidence":0.9,"paddle_high_confidence":0.2}}')
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "bad.json"
            for value in values:
                with self.subTest(value=value):
                    path.write_text(value, encoding="utf-8")
                    with self.assertRaises(ValueError):
                        V03Pipeline(path)

    def test_windows_bom_config_is_readable(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "bom.json"
            path.write_text('{"recognition":{"use_qwen":false}}', encoding="utf-8-sig")
            self.assertFalse(V03Pipeline(path).config["recognition"]["use_qwen"])

    def test_overlay_displays_v03_cleaned_text(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "image.png"
            Image.new("RGB", (100, 60), "white").save(path)
            with patch("models.paddle_text_detector.ImageDraw.Draw") as factory:
                factory.return_value.textlength.return_value = 60
                draw_detection_overlay(path, [make_box()], Path(temp) / "overlay.png",
                                       [{"region_id": 1, "cleaned_text": "-F"}])
            label = factory.return_value.text.call_args.args[1]
            self.assertIn("-F", label)

    def test_recognizer_reports_unparseable_result(self):
        recognizer = PaddleTextRecognizer()
        recognizer._model = SimpleNamespace(predict=Mock(return_value=[object()]))
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "crop.png"
            Image.new("RGB", (100, 60)).save(path)
            with self.assertRaises(RecognitionError):
                recognizer.recognize(path)

    def test_split_preserves_rightmost_ink_column(self):
        image = Image.new("RGB", (80, 10), "white")
        draw = ImageDraw.Draw(image)
        draw.rectangle((2, 1, 7, 8), fill="black")
        draw.rectangle((50, 1, 55, 8), fill="black")
        box = make_box()
        box["bbox_xyxy"] = [0, 0, 80, 10]
        children, _ = split_wide_boxes(image, [box])
        self.assertEqual([c["bbox_xyxy"][2] for c in children], [8, 56])


class EvaluationRegressionTest(unittest.TestCase):
    def test_review_candidates_cannot_count_as_two_regions(self):
        metrics = evaluate_image([{"status": "review_needed", "cleaned_text": "B",
                                   "paddle_raw": {"text": "A"}, "qwen_raw": {"text": "B"}}], ["A", "B"])
        self.assertEqual(metrics["review_found"], 1)
        self.assertEqual(metrics["missed"], 1)

    def test_ambiguous_regions_use_one_to_one_matching(self):
        items = [
            {"status": "review_needed", "cleaned_text": "A", "qwen_raw": {"text": "B"}},
            {"status": "review_needed", "cleaned_text": "A"},
        ]
        self.assertEqual(evaluate_image(items, ["A", "B"])["review_found"], 2)

    def test_physical_text_differences_are_not_normalized_away(self):
        for prediction, truth in (("A", "a"), ("2.5a", "25a"), ("qa²", "qa2"), ("-F", "F"), ("qa²", "qa")):
            with self.subTest(prediction=prediction, truth=truth):
                metrics = evaluate_image([{"status": "recognized", "cleaned_text": prediction}], [truth])
                self.assertEqual(metrics["confident_found"], 0)

    def test_fullwidth_whitespace_and_minus_equivalents(self):
        metrics = evaluate_image([{"status": "recognized", "cleaned_text": "−２.５ Ｆ"}], ["-2.5F"])
        self.assertEqual(metrics["confident_found"], 1)


class RunnerRegressionTest(unittest.TestCase):
    def test_packaged_windows_baseline_is_read_without_extraction(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            archive = root / "baseline.zip"
            with zipfile.ZipFile(archive, "w") as zipped:
                zipped.writestr("results\\20260101_sample_hybrid_ocr.json", '{"value":1}')
                zipped.writestr("results\\20260102_sample_hybrid_ocr.json", '{"value":2}')
            with patch.object(run_v03, "RESULT_V02_DIR", root / "not_extracted"), patch.object(run_v03, "BASELINE_ZIP", archive):
                self.assertEqual(run_v03.find_v02_record("sample"), {"value": 2})
            self.assertFalse((root / "not_extracted").exists())

    def test_environment_failure_has_nonzero_exit(self):
        with patch.object(run_v03, "check_runtime", return_value=(None, ["missing dependency"])), contextlib.redirect_stderr(io.StringIO()):
            self.assertEqual(run_v03.main(["--check"]), 2)

    def test_check_mode_does_not_create_results_or_run_ocr(self):
        pipeline = Mock()
        with tempfile.TemporaryDirectory() as temp:
            output = Path(temp) / "results"
            with patch.object(run_v03, "check_runtime", return_value=(pipeline, [])), patch.object(run_v03, "RESULT_V03_DIR", output), contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(run_v03.main(["--check"]), 0)
            pipeline.run.assert_not_called()
            self.assertFalse(output.exists())

    def test_image_failure_has_nonzero_exit_and_report(self):
        pipeline = SimpleNamespace(run=Mock(side_effect=RuntimeError("detector offline")))
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            gt = root / "ground_truth.json"
            gt.write_text('{"images":{"sample":["A"]}}', encoding="utf-8")
            with patch.multiple(run_v03, ROOT=root, RESULT_V03_DIR=root / "out", GT_PATH=gt, IMAGES=[("sample", "sample.png")]), patch.object(run_v03, "check_runtime", return_value=(pipeline, [])), patch.object(run_v03, "find_v02_record", return_value=None), contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(run_v03.main([]), 1)
            summary = json.loads((root / "out/summary_v03.json").read_text())
            self.assertEqual(summary["failed_image_count"], 1)
            self.assertIn("detector offline", summary["per_image"][0]["error"])


if __name__ == "__main__":
    unittest.main()
