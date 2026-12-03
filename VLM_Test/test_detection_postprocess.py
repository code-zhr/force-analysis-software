import sys
import unittest
from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT))

from models.detection_postprocess import dedupe_boxes, iou, split_wide_boxes


def make_box(x1, y1, x2, y2, score=0.9, id_=1):
    return {
        "id": id_,
        "polygon_px": [[x1, y1], [x2, y1], [x2, y2], [x1, y2]],
        "bbox_xyxy": [x1, y1, x2, y2],
        "bbox_1000": [x1, y1, x2, y2],
        "score": score,
    }


class IoUTest(unittest.TestCase):
    def test_identical_is_one(self):
        self.assertAlmostEqual(iou([0, 0, 10, 10], [0, 0, 10, 10]), 1.0)

    def test_disjoint_is_zero(self):
        self.assertEqual(iou([0, 0, 10, 10], [20, 20, 30, 30]), 0.0)


class DedupeTest(unittest.TestCase):
    def test_duplicate_removed_keeps_higher_score(self):
        a = make_box(10, 10, 30, 30, score=0.9, id_=1)
        b = make_box(11, 11, 31, 31, score=0.6, id_=2)
        kept = dedupe_boxes([a, b], iou_threshold=0.9)
        self.assertEqual(len(kept), 1)
        self.assertEqual(kept[0]["score"], 0.9)

    def test_distinct_kept(self):
        a = make_box(10, 10, 30, 30, score=0.9, id_=1)
        b = make_box(100, 10, 120, 30, score=0.8, id_=2)
        kept = dedupe_boxes([a, b])
        self.assertEqual(len(kept), 2)


class SplitWideBoxesTest(unittest.TestCase):
    def _two_blob_image(self):
        img = Image.new("RGB", (200, 40), "white")
        d = ImageDraw.Draw(img)
        d.rectangle((10, 10, 60, 30), fill="black")   # left token
        d.rectangle((140, 10, 190, 30), fill="black")  # right token
        return img

    def test_wide_box_splits_into_two(self):
        img = self._two_blob_image()
        box = make_box(0, 0, 200, 40, score=0.85, id_=1)
        new_boxes, report = split_wide_boxes(img, [box], min_aspect=3.0)
        self.assertEqual(len(new_boxes), 2, report)
        self.assertEqual(len(report), 1)
        self.assertEqual(report[0]["child_count"], 2)
        xs = sorted(b["bbox_xyxy"][0] for b in new_boxes)
        self.assertLess(abs(xs[0] - 10), 5)
        self.assertLess(abs(xs[1] - 140), 5)

    def test_narrow_box_not_split(self):
        img = self._two_blob_image()
        box = make_box(10, 10, 60, 30, score=0.85, id_=1)
        new_boxes, report = split_wide_boxes(img, [box], min_aspect=3.0)
        self.assertEqual(len(new_boxes), 1)
        self.assertEqual(len(report), 0)

    def test_continuous_beam_line_not_split(self):
        img = Image.new("RGB", (200, 40), "white")
        d = ImageDraw.Draw(img)
        d.rectangle((0, 30, 200, 33), fill="black")  # continuous horizontal line
        box = make_box(0, 0, 200, 40, score=0.85, id_=1)
        new_boxes, report = split_wide_boxes(img, [box], min_aspect=3.0)
        self.assertEqual(len(new_boxes), 1, "a continuous line must not fragment")


if __name__ == "__main__":
    unittest.main()
