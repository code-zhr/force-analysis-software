import sys
import tempfile
import unittest
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT))

from models.paddle_text_detector import PaddleTextDetector


class FakeResult:
    json = {
        "res": {
            "dt_polys": [[[10, 12], [40, 12], [40, 24], [10, 24]]],
            "dt_scores": [0.95],
        }
    }


class FakeModel:
    def predict(self, image_path, batch_size=1):
        return [FakeResult()]


class DetectorAdapterTest(unittest.TestCase):
    def test_detect_with_mocked_paddle_result(self):
        with tempfile.TemporaryDirectory() as temp:
            image_path = Path(temp) / "test.png"
            Image.new("RGB", (100, 60), "white").save(image_path)
            detector = PaddleTextDetector()
            detector._model = FakeModel()
            result = detector.detect(image_path)
            self.assertEqual(result["detected_region_count"], 1)
            self.assertEqual(result["items"][0]["bbox_xyxy"], [10, 12, 40, 24])
            self.assertEqual(result["items"][0]["bbox_1000"], [100, 200, 400, 400])


if __name__ == "__main__":
    unittest.main()
