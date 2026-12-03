from __future__ import annotations

import json
import os
import time
from pathlib import Path
from typing import Any

from PIL import Image, ImageDraw, ImageFont


class DetectionError(RuntimeError):
    """Readable error from the local PaddleOCR text detector."""


def _to_plain(value: Any) -> Any:
    if hasattr(value, "tolist"):
        try:
            return value.tolist()
        except Exception:
            pass
    if isinstance(value, tuple):
        return list(value)
    return value


def _extract_result_dict(result_obj: Any) -> dict:
    payload = result_obj if isinstance(result_obj, dict) else getattr(result_obj, "json", None)
    if callable(payload):
        payload = payload()
    if payload is None and hasattr(result_obj, "to_dict"):
        payload = result_obj.to_dict()
    if isinstance(payload, str):
        try:
            payload = json.loads(payload)
        except json.JSONDecodeError:
            payload = {}
    if not isinstance(payload, dict):
        raise DetectionError(
            "PaddleOCR 返回了无法解析的结果对象。请把完整报错和版本信息发给我。"
        )
    if isinstance(payload.get("res"), dict):
        return payload["res"]
    return payload


def normalize_detection_boxes(polygons: Any, scores: Any, width: int, height: int) -> list[dict]:
    """Convert PaddleOCR polygons to pixel xyxy and 0..1000 normalized boxes."""
    boxes: list[dict] = []
    polygons = _to_plain(polygons) or []
    scores = _to_plain(scores) or []

    for index, polygon in enumerate(polygons, start=1):
        polygon = _to_plain(polygon)
        if not isinstance(polygon, (list, tuple)) or len(polygon) < 4:
            continue

        points: list[list[int]] = []
        for point in polygon:
            point = _to_plain(point)
            if not isinstance(point, (list, tuple)) or len(point) < 2:
                continue
            try:
                x = int(round(float(point[0])))
                y = int(round(float(point[1])))
            except (TypeError, ValueError):
                continue
            x = max(0, min(width, x))
            y = max(0, min(height, y))
            points.append([x, y])

        if len(points) < 4:
            continue

        xs = [p[0] for p in points]
        ys = [p[1] for p in points]
        x1, y1 = min(xs), min(ys)
        x2, y2 = max(xs), max(ys)
        if x2 <= x1 or y2 <= y1:
            continue

        score = None
        if index - 1 < len(scores):
            try:
                score = round(float(scores[index - 1]), 5)
            except (TypeError, ValueError):
                score = None

        boxes.append({
            "id": len(boxes) + 1,
            "polygon_px": points,
            "bbox_xyxy": [x1, y1, x2, y2],
            "bbox_1000": [
                int(round(x1 / max(1, width) * 1000)),
                int(round(y1 / max(1, height) * 1000)),
                int(round(x2 / max(1, width) * 1000)),
                int(round(y2 / max(1, height) * 1000)),
            ],
            "score": score,
        })

    # Stable reading order: top-to-bottom, then left-to-right.
    boxes.sort(key=lambda item: (item["bbox_xyxy"][1], item["bbox_xyxy"][0]))
    for index, item in enumerate(boxes, start=1):
        item["id"] = index
    return boxes


class PaddleTextDetector:
    """
    PaddleOCR 3.x TextDetection adapter.
    The detector only finds text regions; it does not recognize their content.
    """

    def __init__(
        self,
        model_name: str = "PP-OCRv5_server_det",
        device: str = "cpu",
        cpu_threads: int = 6,
    ):
        self.model_name = model_name
        self.device = device
        self.cpu_threads = max(1, int(cpu_threads))
        self._model = None

    def _load(self):
        if self._model is not None:
            return
        # The official PaddleOCR docs recommend switching to BOS when HuggingFace
        # model downloads are inaccessible in some network environments.
        os.environ.setdefault("PADDLE_PDX_MODEL_SOURCE", "BOS")
        try:
            from paddleocr import TextDetection
        except Exception as exc:
            raise DetectionError(
                "没有安装 PaddleOCR 文字检测依赖。\n"
                "请在项目目录的 PowerShell 中执行：\n"
                "  .\\setup_detector.ps1\n\n"
                f"详细信息：{exc}"
            ) from exc

        try:
            self._model = TextDetection(
                model_name=self.model_name,
                device=self.device,
                engine="paddle_static",
                cpu_threads=self.cpu_threads,
                enable_mkldnn=False,
            )
        except Exception as exc:
            raise DetectionError(
                "PaddleOCR 文字检测模型初始化失败。\n"
                "请确认已运行 setup_detector.ps1，并允许首次运行下载模型权重。\n"
                f"模型：{self.model_name}\n详细信息：{exc}"
            ) from exc

    def detect(self, image_path: str | Path) -> dict:
        path = Path(image_path)
        if not path.is_file():
            raise DetectionError(f"找不到图片：{path}")

        with Image.open(path) as image:
            width, height = image.size

        self._load()
        started = time.perf_counter()
        try:
            outputs = self._model.predict(str(path), batch_size=1)
        except Exception as exc:
            raise DetectionError(f"PaddleOCR 文字检测执行失败：{exc}") from exc
        elapsed = round(time.perf_counter() - started, 4)

        if not outputs:
            raw_result = {}
        else:
            raw_result = _extract_result_dict(outputs[0])

        polygons = raw_result.get("dt_polys", [])
        scores = raw_result.get("dt_scores", [])
        boxes = normalize_detection_boxes(polygons, scores, width, height)

        return {
            "task": "text_detection",
            "image": str(path),
            "image_size": {"width": width, "height": height},
            "detector": {
                "name": "PaddleOCR TextDetection",
                "model_name": self.model_name,
                "device": self.device,
                "engine": "paddle_static",
            },
            "detector_elapsed_seconds": elapsed,
            "detected_region_count": len(boxes),
            "items": boxes,
            "notes": [
                "本步骤只检测文字区域，不识别区域中的文字内容。",
                "polygon_px 是原图像素坐标；bbox_1000 是相对整张原图归一化到 0..1000 的边界框。",
                "检测框可能包含公式、多个相邻字符或非文字图形，必须人工核对。",
            ],
        }


def draw_detection_overlay(
    image_path: str | Path,
    boxes: list[dict],
    output_path: str | Path,
    recognized_items: list[dict] | None = None,
) -> Path:
    source_path = Path(image_path)
    output_path = Path(output_path)
    output_path.parent.mkdir(parents=True, exist_ok=True)

    with Image.open(source_path) as source:
        image = source.convert("RGB")

    draw = ImageDraw.Draw(image)
    try:
        font = ImageFont.truetype("arial.ttf", max(12, min(22, image.width // 35)))
    except Exception:
        font = ImageFont.load_default()

    text_by_region = {}
    if recognized_items:
        text_by_region = {
            item.get("region_id"): item.get("cleaned_text", item.get("text", ""))
            for item in recognized_items
        }

    line_width = max(2, min(5, round(max(image.size) / 350)))
    for box in boxes:
        points = [tuple(p) for p in box.get("polygon_px", [])]
        if len(points) >= 4:
            draw.line(points + [points[0]], fill=(0, 180, 70), width=line_width, joint="curve")
        x1, y1, x2, y2 = box.get("bbox_xyxy", [0, 0, 0, 0])
        label = str(box.get("id", "?"))
        recognized = text_by_region.get(box.get("id"))
        if recognized:
            # Pillow's ImageDraw.textlength() raises ValueError for strings
            # containing line breaks. VLM responses can be multiline, so
            # flatten whitespace for the one-line overlay label only.
            recognized_one_line = " ".join(str(recognized).split())
            if recognized_one_line:
                label += ": " + recognized_one_line[:18]
        label_w = max(24, int(draw.textlength(label, font=font)) + 8)
        label_h = max(18, int(font.size) + 6 if hasattr(font, "size") else 18)
        top = max(0, y1 - label_h)
        draw.rectangle((x1, top, min(image.width, x1 + label_w), top + label_h), fill=(0, 140, 55))
        draw.text((x1 + 3, top + 2), label, fill=(255, 255, 255), font=font)

    image.save(output_path)
    return output_path


def crop_detection_regions(
    image_path: str | Path,
    boxes: list[dict],
    output_dir: str | Path,
) -> list[Path]:
    source_path = Path(image_path)
    output_dir = Path(output_dir)
    output_dir.mkdir(parents=True, exist_ok=True)
    crop_paths: list[Path] = []

    with Image.open(source_path) as source:
        image = source.convert("RGB")
        width, height = image.size

        for box in boxes:
            x1, y1, x2, y2 = box["bbox_xyxy"]
            bw = max(1, x2 - x1)
            bh = max(1, y2 - y1)
            pad_x = max(5, int(round(bw * 0.25)))
            pad_y = max(5, int(round(bh * 0.55)))
            left = max(0, x1 - pad_x)
            top = max(0, y1 - pad_y)
            right = min(width, x2 + pad_x)
            bottom = min(height, y2 + pad_y)

            crop = image.crop((left, top, right, bottom))
            # Upscale small labels before passing them to the VLM.
            max_side = max(crop.size)
            scale = min(8.0, max(2.0, 256.0 / max(1, max_side)))
            new_size = (max(1, int(round(crop.width * scale))), max(1, int(round(crop.height * scale))))
            crop = crop.resize(new_size, Image.Resampling.LANCZOS)

            margin = max(16, min(40, int(round(max(crop.size) * 0.08))))
            canvas = Image.new("RGB", (crop.width + margin * 2, crop.height + margin * 2), "white")
            canvas.paste(crop, (margin, margin))

            out = output_dir / f"region_{box['id']:03d}.png"
            canvas.save(out)
            crop_paths.append(out)

    return crop_paths
