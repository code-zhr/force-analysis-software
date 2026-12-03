"""Pure, Paddle-independent post-processing for PaddleOCR detection boxes.

These helpers address the V0.2 failure modes that live *after* the detector:

* overlapping duplicate boxes for the same text (dedupe by IoU);
* a single wide box that swallowed several labels / an arrow (split on
  full-height vertical gaps in the ink projection);
* reading-order sorting (already present upstream, kept here for tests).

They operate on the normalized box dicts produced by
``normalize_detection_boxes`` and a PIL image, so they can be unit-tested
without PaddlePaddle.
"""

from __future__ import annotations

from typing import Iterable

import numpy as np
from PIL import Image

DEFAULT_INK_THRESHOLD = 170  # gray value below which a pixel counts as ink


def _gray_array(image: Image.Image) -> np.ndarray:
    return np.asarray(image.convert("L"), dtype=np.uint8)


def iou(a: list[int], b: list[int]) -> float:
    """Intersection over union of two [x1, y1, x2, y2] boxes."""
    ax1, ay1, ax2, ay2 = a
    bx1, by1, bx2, by2 = b
    ix1, iy1 = max(ax1, bx1), max(ay1, by1)
    ix2, iy2 = min(ax2, bx2), min(ay2, by2)
    iw, ih = max(0, ix2 - ix1), max(0, iy2 - iy1)
    inter = iw * ih
    area_a = max(1, (ax2 - ax1) * (ay2 - ay1))
    area_b = max(1, (bx2 - bx1) * (by2 - by1))
    return inter / max(1, area_a + area_b - inter)


def _contained_ratio(outer: list[int], inner: list[int]) -> float:
    """Fraction of ``inner``'s area that lies inside ``outer`` (0..1)."""
    ax1, ay1, ax2, ay2 = outer
    bx1, by1, bx2, by2 = inner
    ix1, iy1 = max(ax1, bx1), max(ay1, by1)
    ix2, iy2 = min(ax2, bx2), min(ay2, by2)
    iw, ih = max(0, ix2 - ix1), max(0, iy2 - iy1)
    inter = iw * ih
    return inter / max(1, (bx2 - bx1) * (by2 - by1))


def dedupe_boxes(boxes: list[dict], iou_threshold: float = 0.75, contain_threshold: float = 0.9) -> list[dict]:
    """Drop boxes that are near duplicates of an already-kept box.

    A box is dropped when it overlaps an existing box with IoU >=
    ``iou_threshold``, or when it is almost entirely contained inside one.
    Keeps the higher-score box (or the larger one when scores are missing) so
    the same text is not emitted twice.
    """
    kept: list[dict] = []
    order = sorted(
        boxes,
        key=lambda b: (b.get("score") if b.get("score") is not None else 0.0),
        reverse=True,
    )
    for box in order:
        dup = False
        for existing in kept:
            if iou(box["bbox_xyxy"], existing["bbox_xyxy"]) >= iou_threshold:
                dup = True
                break
            if _contained_ratio(existing["bbox_xyxy"], box["bbox_xyxy"]) >= contain_threshold:
                dup = True
                break
        if not dup:
            kept.append(box)
    kept.sort(key=lambda b: (b["bbox_xyxy"][1], b["bbox_xyxy"][0]))
    return kept


def _split_bounds(x1: int, y1: int, x2: int, y2: int, ink: np.ndarray) -> list[tuple[int, int, int, int]]:
    """Return sub-boxes (x1, y1, x2, y2) by splitting on full-height vertical gaps.

    ``ink`` is a boolean 2D array (rows=height, cols=width) of the box region.
    A column is "ink" if any of its pixels is dark, so a *full-height* gap is
    the only thing that separates two sub-boxes; small intra-word gaps are
    merged back with a horizontal closing kernel before segmentation.
    """
    h, w = ink.shape
    if h == 0 or w == 0:
        return [(x1, y1, x2, y2)]

    col_ink = ink.any(axis=0)  # shape (w,)

    # Run-length encode contiguous ink columns (exact boundaries).
    runs: list[tuple[int, int]] = []
    start = None
    for i, val in enumerate(col_ink):
        if val and start is None:
            start = i
        elif not val and start is not None:
            runs.append((start, i - 1))
            start = None
    if start is not None:
        runs.append((start, len(col_ink) - 1))

    if len(runs) <= 1:
        return [(x1, y1, x2, y2)]

    # First merge runs separated only by a glyph-to-glyph gap (keeps "qa",
    # "F=qa" whole). Only a full-height gap larger than ``merge_gap`` is
    # considered a real separation.
    merge_gap = max(1, int(round(h * 0.3)))
    merged: list[list[int]] = []
    for s, e in runs:
        if merged and (s - merged[-1][1] - 1) <= merge_gap:
            merged[-1][1] = e
        else:
            merged.append([s, e])

    if len(merged) <= 1:
        return [(x1, y1, x2, y2)]

    sub_boxes: list[tuple[int, int, int, int]] = []
    for s, e in merged:
        sub_boxes.append((x1 + s, y1, x1 + e + 1, y2))
    return sub_boxes


def split_wide_boxes(
    image: Image.Image,
    boxes: list[dict],
    min_aspect: float = 3.0,
    ink_threshold: int = DEFAULT_INK_THRESHOLD,
) -> tuple[list[dict], list[dict]]:
    """Split axis-aligned boxes whose width/height ratio exceeds ``min_aspect``.

    Returns ``(new_boxes, split_report)``. ``new_boxes`` is the flat list of
    boxes with split children replacing their parent. ``split_report`` records
    ``{"parent_id", "child_count", "parent_bbox", "child_bboxes"}`` for
    traceability.
    """
    gray = _gray_array(image)
    new_boxes: list[dict] = []
    report: list[dict] = []

    for box in boxes:
        x1, y1, x2, y2 = box["bbox_xyxy"]
        w, h = x2 - x1, y2 - y1
        if h <= 0 or w <= 0:
            new_boxes.append(box)
            continue
        if (w / h) < min_aspect:
            new_boxes.append(box)
            continue

        region = gray[max(0, y1):min(gray.shape[0], y2), max(0, x1):min(gray.shape[1], x2)]
        ink = region < ink_threshold
        children = _split_bounds(x1, y1, x2, y2, ink)
        if len(children) <= 1:
            new_boxes.append(box)
            continue

        child_boxes = []
        for idx, (cx1, cy1, cx2, cy2) in enumerate(children):
            if cx2 - cx1 < 2 or cy2 - cy1 < 2:
                continue
            child = dict(box)
            child["polygon_px"] = [[cx1, cy1], [cx2, cy1], [cx2, cy2], [cx1, cy2]]
            child["bbox_xyxy"] = [cx1, cy1, cx2, cy2]
            child["bbox_1000"] = [
                int(round(cx1 / max(1, gray.shape[1]) * 1000)),
                int(round(cy1 / max(1, gray.shape[0]) * 1000)),
                int(round(cx2 / max(1, gray.shape[1]) * 1000)),
                int(round(cy2 / max(1, gray.shape[0]) * 1000)),
            ]
            child["split_from"] = box.get("id")
            child_boxes.append(child)

        if len(child_boxes) >= 2:
            report.append({
                "parent_id": box.get("id"),
                "child_count": len(child_boxes),
                "parent_bbox": box["bbox_xyxy"],
                "child_bboxes": [c["bbox_xyxy"] for c in child_boxes],
            })
            new_boxes.extend(child_boxes)
        else:
            new_boxes.append(box)

    # Re-sort into stable reading order and reassign ids.
    new_boxes.sort(key=lambda b: (b["bbox_xyxy"][1], b["bbox_xyxy"][0]))
    for idx, b in enumerate(new_boxes, start=1):
        b["id"] = idx
    return new_boxes, report
