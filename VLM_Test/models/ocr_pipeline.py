"""V0.3 OCR pipeline.

Orchestrates: PaddleOCR text detection (with tuned parameters and optional
pre-upscaling) -> box post-processing (dedupe + split) -> adaptive cropping ->
dual recognition (PaddleOCR rec as primary, local Qwen3-VL as secondary for
low-confidence / math / graphic-ambiguous regions) -> cross-checked output.

This is a headless, importable pipeline used by run_v03.py. It deliberately
does not touch the V0.2 files; results go to a V0.3 output directory.
"""

from __future__ import annotations

import json
import os
import re
import tempfile
import time
from datetime import datetime
from pathlib import Path
from typing import Any

from PIL import Image

from models.ollama_client import OllamaClient
from models.paddle_text_detector import (
    DetectionError, _extract_result_dict, _to_plain,
    normalize_detection_boxes, draw_detection_overlay,
)
from models.paddle_text_recognizer import PaddleTextRecognizer, prepare_crop_for_paddle
from models.detection_postprocess import dedupe_boxes, split_wide_boxes

CROP_RECOGNITION_PROMPT = """你正在查看一张从结构力学教材图片中裁剪出来的小图。
请只抄录这个裁剪区域中实际清楚可见的文字、字母、数字或数学表达式。
要求：
1. 不要猜测，不要补全被遮挡或看不清的字符。
2. 保留大小写、数字、上下标和正负号，例如 qa²、M_c、2a。
3. 不要描述梁线、箭头、支座等图形。
4. 如果区域里没有可辨认文字，只回复：[无可辨认文字]
5. 只输出识别到的原文，不要解释，不要输出 JSON，不要使用 Markdown 代码块。"""

# Characters that indicate a box holds only a drawn graphic (arrow / line),
# not text. Used to filter supports/arrows/dimension lines after recognition.
GRAPHIC_CHARS = set("→←↑↓↔↕|—–‐―│┃\\/·▪◦●▲△■□○◇◆★☆-–‐‑")

# PaddleOCR's server_rec emits LaTeX-style garbage when it encounters math
# (superscripts/subscripts). Any of these tokens means the result is unusable
# and the region must be cross-checked with the VLM.
LATEX_INDICATORS = ("$", "\\", "{", "}", "frac", "fra", "mathrm", "mathrm")
MATH_MARKERS = ["²", "³", "⁴", "⁰", "¹", "⁵", "⁶", "⁷", "⁸", "⁹", "=", "_", "/", "×", "·", "°", "√", "(", ")"]


def _load_v03_config(path: Path) -> dict:
    defaults: dict[str, Any] = {
        "ollama_url": "http://127.0.0.1:11434",
        "ollama_model": "qwen3-vl:2b-instruct",
        "temperature": 0.0,
        "timeout_seconds": 900,
        "detector": {
            "model_name": "PP-OCRv5_server_det",
            "device": "cpu",
            "cpu_threads": 6,
            "limit_side_len": 1536,
            "limit_type": "max",
            "thresh": 0.3,
            "box_thresh": 0.3,
            "unclip_ratio": 1.6,
            "pre_scale": {"enabled": False, "min_long_side": 1100, "max_scale": 4.0},
        },
        "recognizer": {"model_name": "PP-OCRv5_server_rec", "device": "cpu", "cpu_threads": 6},
        "postprocess": {
            "dedupe_iou": 0.75,
            "dedupe_contain": 0.9,
            "split_min_aspect": 3.0,
            "split_ink_threshold": 170,
        },
        "crop": {
            "min_pad": 6,
            "pad_ratio_x": 0.15,
            "pad_ratio_y": 0.35,
            "target_min_side": 256,
            "max_scale": 12.0,
            "max_pixel_side": 1400,
            "margin": 24,
        },
        "recognition": {
            "paddle_high_confidence": 0.85,
            "paddle_low_confidence": 0.45,
            "use_qwen": True,
            "math_markers": list(MATH_MARKERS),
        },
    }

    def _merge(base: dict, override: dict) -> dict:
        out = dict(base)
        for k, v in override.items():
            if isinstance(v, dict) and isinstance(base.get(k), dict):
                out[k] = _merge(base[k], v)
            else:
                out[k] = v
        return out

    path = Path(path)
    try:
        loaded = json.loads(path.read_text(encoding="utf-8-sig"))
    except (OSError, ValueError) as exc:
        raise ValueError(f"无法读取 V0.3 配置文件 {path}：{exc}") from exc
    if not isinstance(loaded, dict):
        raise ValueError(f"V0.3 配置顶层必须是 JSON 对象：{path}")
    for key, default in defaults.items():
        if isinstance(default, dict) and key in loaded and not isinstance(loaded[key], dict):
            raise ValueError(f"V0.3 配置的 {key} 必须是 JSON 对象：{path}")
    config = _merge(defaults, loaded)
    recognition = config["recognition"]
    try:
        low = float(recognition["paddle_low_confidence"])
        high = float(recognition["paddle_high_confidence"])
        if not 0 <= low <= high <= 1:
            raise ValueError("需要 0 <= paddle_low_confidence <= paddle_high_confidence <= 1")
        if not isinstance(recognition["use_qwen"], bool):
            raise ValueError("recognition.use_qwen 必须是 true 或 false")
        markers = recognition["math_markers"]
        if not isinstance(markers, list) or any(not isinstance(m, str) or not m for m in markers):
            raise ValueError("recognition.math_markers 必须是非空字符串组成的列表")
        for section, keys in {
            "crop": ("target_min_side", "max_scale", "max_pixel_side"),
            "detector": ("cpu_threads", "limit_side_len"),
            "recognizer": ("cpu_threads",),
        }.items():
            for key in keys:
                if float(config[section][key]) <= 0:
                    raise ValueError(f"{section}.{key} 必须大于 0")
        for key in ("min_pad", "pad_ratio_x", "pad_ratio_y", "margin"):
            if float(config["crop"][key]) < 0:
                raise ValueError(f"crop.{key} 不能小于 0")
        if float(config["timeout_seconds"]) <= 0:
            raise ValueError("timeout_seconds 必须大于 0")
    except (TypeError, ValueError) as exc:
        raise ValueError(f"V0.3 配置值无效 {path}：{exc}") from exc
    return config


def norm_text(value: str) -> str:
    """Collapse all whitespace for engine-comparison purposes."""
    return re.sub(r"\s+", "", (value or "")).strip()


# Characters that may legitimately appear *inside* a label but are only noise
# at the edges (e.g. a VLM reading a hinge circle or dimension line as "|",
# "-", or an arrow next to the actual character).
# A leading/trailing minus may be a physical sign. Preserve it for review.
NOISE_EDGE_CHARS = "|→←↑↓↔·•∙…"


def clean_response(value: str) -> str:
    """Strip code fences, surrounding quotes, "no text" markers and edge noise
    from a model answer. Keeps the raw output stored separately."""
    text = (value or "").strip()
    text = re.sub(r"^```(?:text|json|latex)?\s*", "", text, flags=re.IGNORECASE)
    text = re.sub(r"\s*```$", "", text)
    text = text.strip().strip('"').strip("'")
    # "[无可辨认文字]" means "no readable text" and must not be treated as text.
    text = re.sub(r"\[?无可辨认文字\]?", "", text)
    text = text.strip(NOISE_EDGE_CHARS).strip()
    return text


def is_graphic_like(text: str) -> bool:
    """True when the stripped text is made only of arrow/line glyphs (a drawn
    graphic misdetected as text)."""
    t = norm_text(text)
    if not t:
        return False
    return all(ch in GRAPHIC_CHARS for ch in t)


def is_latex_garbage(text: str) -> bool:
    return any(k in (text or "") for k in LATEX_INDICATORS)


class V03Pipeline:
    def __init__(self, config_path: Path | None = None):
        self.config = _load_v03_config(config_path) if config_path else _load_v03_config(
            Path(__file__).resolve().parent.parent / "config" / "config_v03.json"
        )
        self._detector = None
        self._recognizer: PaddleTextRecognizer | None = None
        self._ollama: OllamaClient | None = None

    # -- lazy backends ----------------------------------------------------
    def _get_detector(self):
        if self._detector is None:
            cfg = self.config["detector"]
            os.environ.setdefault("PADDLE_PDX_MODEL_SOURCE", "BOS")
            os.environ.setdefault("PADDLE_PDX_DISABLE_MODEL_SOURCE_CHECK", "True")
            from paddleocr import TextDetection
            self._detector = TextDetection(
                model_name=cfg["model_name"],
                device=cfg["device"],
                engine="paddle_static",
                cpu_threads=int(cfg["cpu_threads"]),
                enable_mkldnn=False,
                limit_side_len=cfg.get("limit_side_len"),
                limit_type=cfg.get("limit_type"),
                thresh=cfg.get("thresh"),
                box_thresh=cfg.get("box_thresh"),
                unclip_ratio=cfg.get("unclip_ratio"),
            )
        return self._detector

    def _get_recognizer(self) -> PaddleTextRecognizer:
        if self._recognizer is None:
            cfg = self.config["recognizer"]
            self._recognizer = PaddleTextRecognizer(
                model_name=cfg["model_name"],
                device=cfg["device"],
                cpu_threads=int(cfg["cpu_threads"]),
            )
        return self._recognizer

    def _get_ollama(self) -> OllamaClient:
        if self._ollama is None:
            self._ollama = OllamaClient(
                base_url=self.config["ollama_url"],
                timeout=int(self.config.get("timeout_seconds", 900)),
            )
        return self._ollama

    # -- detection ---------------------------------------------------------
    def detect(self, image_path: str | Path) -> dict:
        path = Path(image_path)
        cfg = self.config["detector"]
        with Image.open(path) as im:
            image = im.convert("RGB")
        width, height = image.size

        scale = 1.0
        pre_cfg = cfg.get("pre_scale", {})
        if pre_cfg.get("enabled"):
            long_side = max(width, height)
            min_long = float(pre_cfg.get("min_long_side", 1100))
            if long_side < min_long:
                scale = min(float(pre_cfg.get("max_scale", 4.0)), min_long / long_side)

        # Load before creating temporary files so initialization failures
        # cannot leave an upscaled source image behind.
        model = self._get_detector()
        predict_path = path
        tmp_dir = None
        if scale > 1.0 + 1e-6:
            tmp_dir = tempfile.TemporaryDirectory()
            upscaled = image.resize(
                (max(1, round(width * scale)), max(1, round(height * scale))),
                Image.Resampling.LANCZOS,
            )
            predict_path = Path(tmp_dir.name) / "upscaled.png"
            upscaled.save(predict_path)

        started = time.perf_counter()
        try:
            outputs = list(model.predict(str(predict_path), batch_size=1))
            raw = _extract_result_dict(outputs[0]) if outputs else {}
        except Exception as exc:
            raise DetectionError(f"PaddleOCR V0.3 文字检测执行失败：{exc}") from exc
        finally:
            if tmp_dir is not None:
                tmp_dir.cleanup()
        elapsed = round(time.perf_counter() - started, 4)

        polys = _to_plain(raw.get("dt_polys", []))
        scores = _to_plain(raw.get("dt_scores", []))
        polys = [] if polys is None else polys
        scores = [] if scores is None else scores

        # Map coordinates back to the original resolution.
        def _scale_point(pt: Any) -> list[float]:
            p = _to_plain(pt)
            return [float(p[0]) / scale, float(p[1]) / scale]

        scaled_polys = [[_scale_point(p) for p in poly] for poly in polys]
        boxes = normalize_detection_boxes(scaled_polys, scores, width, height)

        return {
            "image_size": {"width": width, "height": height},
            "detector_elapsed_seconds": elapsed,
            "detector_scale": round(scale, 4),
            "raw_region_count": len(boxes),
            "boxes": boxes,
        }

    # -- cropping -----------------------------------------------------------
    def crop_region(self, image: Image.Image, box: dict, out_dir: Path) -> tuple[Path, Path]:
        cfg = self.config["crop"]
        x1, y1, x2, y2 = box["bbox_xyxy"]
        W, H = image.size
        bw = max(1, x2 - x1)
        bh = max(1, y2 - y1)
        pad_x = max(int(cfg["min_pad"]), int(round(bw * float(cfg["pad_ratio_x"]))))
        pad_y = max(int(cfg["min_pad"]), int(round(bh * float(cfg["pad_ratio_y"]))))
        left = max(0, x1 - pad_x)
        top = max(0, y1 - pad_y)
        right = min(W, x2 + pad_x)
        bottom = min(H, y2 + pad_y)

        crop = image.crop((left, top, right, bottom))
        min_side = min(crop.size)
        max_side = max(crop.size)
        target = int(cfg["target_min_side"])
        max_pixel = int(cfg.get("max_pixel_side", 1400))
        if min_side < target:
            s = min(float(cfg["max_scale"]), target / max(1, min_side))
            # Do not let a wide label blow up to an absurd width.
            if max_side * s > max_pixel:
                s = max(1.0, max_pixel / max(1, max_side))
            crop = crop.resize((max(1, round(crop.width * s)), max(1, round(crop.height * s))), Image.Resampling.LANCZOS)

        margin = int(cfg["margin"])
        canvas = Image.new("RGB", (crop.width + margin * 2, crop.height + margin * 2), "white")
        canvas.paste(crop, (margin, margin))

        out_dir.mkdir(parents=True, exist_ok=True)
        rgb_path = out_dir / f"region_{box['id']:03d}.png"
        canvas.save(rgb_path)
        paddle_path = prepare_crop_for_paddle(rgb_path)
        return rgb_path, paddle_path

    # -- recognition ---------------------------------------------------------
    def _qwen_recognize(self, crop_path: Path) -> dict:
        client = self._get_ollama()
        model = self.config["ollama_model"]
        try:
            result = client.chat(
                model,
                crop_path,
                CROP_RECOGNITION_PROMPT,
                temperature=float(self.config.get("temperature", 0.0)),
                num_predict=128,
            )
            return {
                "text": result.get("content", ""),
                "elapsed_seconds": result.get("total_seconds"),
                "error": None,
            }
        except Exception as exc:  # keep engine failure non-fatal per region
            return {"text": "", "elapsed_seconds": None, "error": str(exc)}

    def _needs_qwen(self, paddle_text: str, paddle_score: float | None) -> bool:
        if not self.config["recognition"].get("use_qwen", True):
            return False
        if paddle_score is None:
            return True
        if not paddle_text:
            return True
        if paddle_score < float(self.config["recognition"]["paddle_high_confidence"]):
            return True
        if self._is_ambiguous(paddle_text):
            return True
        return False

    def _is_ambiguous(self, text: str) -> bool:
        return (is_latex_garbage(text) or is_graphic_like(text)
                or any(marker in text for marker in self.config["recognition"]["math_markers"]))

    def _reconcile(self, paddle_text: str, paddle_score: float | None, qwen: dict | None) -> dict:
        q = clean_response(qwen["text"]) if qwen and not qwen.get("error") else ""
        p = clean_response(paddle_text)
        high = float(self.config["recognition"]["paddle_high_confidence"])
        low = float(self.config["recognition"]["paddle_low_confidence"])

        def paddle_conf() -> str:
            if paddle_score is None:
                return "low"
            if paddle_score >= high:
                return "high"
            if paddle_score >= low:
                return "medium"
            return "low"

        p_garbage = is_latex_garbage(p)
        p_graphic = is_graphic_like(p) or is_graphic_like(paddle_text)
        q_garbage = is_latex_garbage(q)
        q_graphic = is_graphic_like(q) or (
            bool(qwen) and not qwen.get("error") and is_graphic_like(qwen.get("text", ""))
        )
        p_clean = bool(p) and not p_garbage and not p_graphic
        q_clean = bool(q) and not q_garbage and not q_graphic

        if qwen is None:
            if p_graphic:
                return {"cleaned_text": p or paddle_text, "status": "non_text", "confidence": "low", "review_reason": "区域仅含箭头/图形"}
            if not p:
                return {"cleaned_text": "", "status": "unreadable_or_nontext", "confidence": "low", "review_reason": None}
            if p_garbage or self._is_ambiguous(p) or paddle_conf() != "high":
                return {"cleaned_text": p, "status": "review_needed", "confidence": "low", "review_reason": "未完成 Qwen 交叉核验，需要人工审核"}
            return {"cleaned_text": p, "status": "recognized", "confidence": "high", "review_reason": None}

        # Nothing useful from either engine.
        if not p_clean and not q_clean:
            if p_graphic or q_graphic:
                final = (p or paddle_text) if p_graphic else (q or qwen.get("text", ""))
                return {"cleaned_text": final, "status": "non_text", "confidence": "low", "review_reason": "区域仅含箭头/图形"}
            if qwen.get("error"):
                return {"cleaned_text": p, "status": "recognition_error", "confidence": "low", "review_reason": "识别后端调用失败，请检查 error 字段"}
            return {"cleaned_text": "", "status": "unreadable_or_nontext", "confidence": "low", "review_reason": None}

        # Qwen produced clean text, paddle produced garbage/graphic/nothing
        # (the typical math-expression case, e.g. qa², M_c, F=qa).
        if q_clean and not p_clean:
            return {"cleaned_text": q, "status": "recognized", "confidence": "medium", "review_reason": None}

        # Paddle produced clean text, Qwen produced garbage/graphic/nothing.
        if p_clean and not q_clean:
            if paddle_score is not None and paddle_score >= high and not self._is_ambiguous(p) and not qwen.get("error") and not q_graphic:
                return {"cleaned_text": p, "status": "recognized", "confidence": "high", "review_reason": None}
            return {"cleaned_text": p, "status": "review_needed", "confidence": "low", "review_reason": "Qwen 未给出有效文字"}

        # Both engines gave clean text.
        if norm_text(p) == norm_text(q):
            return {"cleaned_text": p, "status": "recognized", "confidence": "high", "review_reason": None}
        # Genuine disagreement -> do not guess; hand to a human. Use the VLM's
        # reading as the candidate (it wins the majority of these cases for
        # math and ambiguous glyphs) but always flag the item for review.
        return {
            "cleaned_text": q,
            "status": "review_needed",
            "confidence": "low",
            "review_reason": "PaddleOCR 与 Qwen 结果不一致",
        }

    def recognize_region(self, image: Image.Image, box: dict, out_dir: Path) -> dict:
        rgb_path, paddle_path = self.crop_region(image, box, out_dir)

        paddle_raw: dict[str, Any]
        try:
            paddle_raw = self._get_recognizer().recognize(paddle_path)
        except Exception as exc:
            paddle_raw = {"text": "", "score": None, "elapsed_seconds": None, "error": str(exc)}

        paddle_text = paddle_raw.get("text", "") or ""
        paddle_score = paddle_raw.get("score")

        qwen_raw = None
        if self._needs_qwen(paddle_text, paddle_score):
            qwen_raw = self._qwen_recognize(rgb_path)

        reconciled = self._reconcile(paddle_text, paddle_score, qwen_raw)
        if paddle_raw.get("error") and (qwen_raw is None or qwen_raw.get("error")):
            reconciled = {"cleaned_text": "", "status": "recognition_error", "confidence": "low", "review_reason": "可用识别后端均调用失败"}

        item = {
            "region_id": box["id"],
            "bbox_xyxy": box["bbox_xyxy"],
            "bbox_1000": box["bbox_1000"],
            "polygon_px": box["polygon_px"],
            "detector_score": box.get("score"),
            "split_from": box.get("split_from"),
            "crop_file": str(rgb_path),
            "paddle_crop_file": str(paddle_path),
            "paddle_raw": {
                "text": paddle_text,
                "score": paddle_score,
                "elapsed_seconds": paddle_raw.get("elapsed_seconds"),
                "error": paddle_raw.get("error"),
            },
            "qwen_raw": qwen_raw,
            "cleaned_text": reconciled["cleaned_text"],
            "status": reconciled["status"],
            "confidence": reconciled["confidence"],
            "review_reason": reconciled["review_reason"],
            "error": paddle_raw.get("error") or (qwen_raw or {}).get("error"),
        }
        return item

    # -- full run ------------------------------------------------------------
    def run(self, image_path: str | Path, out_dir: str | Path, run_id: str | None = None) -> dict:
        path = Path(image_path)
        out_dir = Path(out_dir)
        run_id = run_id or datetime.now().strftime("%Y%m%d_%H%M%S_%f")
        crop_dir = out_dir / "crops" / run_id / path.stem
        vis_dir = out_dir / "visualizations"
        crop_dir.mkdir(parents=True, exist_ok=True)
        vis_dir.mkdir(parents=True, exist_ok=True)

        started = time.perf_counter()

        detection = self.detect(path)
        boxes = detection["boxes"]

        with Image.open(path) as im:
            image = im.convert("RGB")

        # Box post-processing.
        pp_cfg = self.config["postprocess"]
        raw_count = detection["raw_region_count"]
        boxes = dedupe_boxes(boxes, iou_threshold=pp_cfg["dedupe_iou"], contain_threshold=pp_cfg["dedupe_contain"])
        deduped_count = raw_count - len(boxes)
        boxes, split_report = split_wide_boxes(
            image, boxes, min_aspect=pp_cfg["split_min_aspect"], ink_threshold=pp_cfg["split_ink_threshold"]
        )

        items = []
        for box in boxes:
            items.append(self.recognize_region(image, box, crop_dir))

        elapsed = round(time.perf_counter() - started, 3)

        vis_path = vis_dir / f"{run_id}_{path.stem}_hybrid.png"
        visualization_error = None
        try:
            draw_detection_overlay(path, boxes, vis_path, recognized_items=items)
        except Exception as exc:
            vis_path = None
            visualization_error = str(exc)

        recognized = sum(1 for it in items if it["status"] == "recognized")
        review = sum(1 for it in items if it["status"] == "review_needed")
        non_text = sum(1 for it in items if it["status"] == "non_text")

        record = {
            "created_at": datetime.now().astimezone().isoformat(timespec="seconds"),
            "app": "VLM-Test",
            "app_version": "0.3.1",
            "task": "paddle_detection_postprocess_dual_recognition",
            "image": str(path),
            "image_size": detection["image_size"],
            "detector": {
                "name": "PaddleOCR TextDetection",
                "model_name": self.config["detector"]["model_name"],
                "device": self.config["detector"]["device"],
                "engine": "paddle_static",
                "thresh": self.config["detector"].get("thresh"),
                "box_thresh": self.config["detector"].get("box_thresh"),
                "unclip_ratio": self.config["detector"].get("unclip_ratio"),
                "limit_side_len": self.config["detector"].get("limit_side_len"),
                "pre_scale": detection["detector_scale"],
            },
            "detector_elapsed_seconds": detection["detector_elapsed_seconds"],
            "detector_raw_region_count": detection["raw_region_count"],
            "detected_region_count": len(boxes),
            "postprocess_report": {
                "deduped": deduped_count,
                "split_count": len(split_report),
                "splits": split_report,
            },
            "recognizer": {
                "provider": "PaddleOCR server_rec (primary) + Ollama Qwen3-VL (secondary)",
                "paddle_model": self.config["recognizer"]["model_name"],
                "ollama_model": self.config["ollama_model"],
            },
            "elapsed_seconds_wall_clock": elapsed,
            "summary": {
                "recognized": recognized,
                "review_needed": review,
                "non_text": non_text,
                "unreadable_or_error": len(items) - recognized - review - non_text,
                "recognition_error": sum(it["status"] == "recognition_error" for it in items),
            },
            "items": items,
            "visualization_file": str(vis_path) if vis_path else None,
            "visualization_error": visualization_error,
            "notes": [
                "bbox 来自 PaddleOCR 文字检测（含调参与前处理），不是 VLM 自行估计。",
                "PaddleOCR 负责常规文字；低置信度/数学表达式/图形歧义区域交由 Qwen3-VL 交叉核验。",
                "两引擎结果不一致的项标记为 review_needed（待人工审核），不做猜测补全。",
                "status=non_text 表示检测框只含箭头/梁线/支座等图形，已从识别文字中剔除。",
                "本结果是 OCR 中间数据，不是 RodStudioCpp 可直接导入的结构模型 JSON。",
            ],
        }
        return record
