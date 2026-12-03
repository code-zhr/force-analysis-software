import sys
import tempfile
import unittest
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT))

from models.paddle_text_detector import (
    normalize_detection_boxes,
    draw_detection_overlay,
    crop_detection_regions,
)


class DetectionHelpersTest(unittest.TestCase):
    def test_normalize_polygon_to_1000(self):
        polygons = [[[10, 20], [30, 20], [30, 40], [10, 40]]]
        boxes = normalize_detection_boxes(polygons, [0.91], 100, 100)
        self.assertEqual(len(boxes), 1)
        self.assertEqual(boxes[0]["bbox_xyxy"], [10, 20, 30, 40])
        self.assertEqual(boxes[0]["bbox_1000"], [100, 200, 300, 400])
        self.assertEqual(boxes[0]["score"], 0.91)

    def test_crop_and_overlay(self):
        with tempfile.TemporaryDirectory() as temp:
            temp = Path(temp)
            source = temp / "source.png"
            Image.new("RGB", (100, 80), "white").save(source)
            boxes = normalize_detection_boxes(
                [[[20, 20], [50, 20], [50, 35], [20, 35]]],
                [0.88],
                100,
                80,
            )
            crops = crop_detection_regions(source, boxes, temp / "crops")
            self.assertEqual(len(crops), 1)
            self.assertTrue(crops[0].is_file())
            overlay = draw_detection_overlay(source, boxes, temp / "overlay.png")
            self.assertTrue(overlay.is_file())


if __name__ == "__main__":
    unittest.main()
