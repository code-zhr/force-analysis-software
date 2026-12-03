from __future__ import annotations

import os
import time
from pathlib import Path
from typing import Any

from PIL import Image


class RecognitionError(RuntimeError):
    """Readable error from the local PaddleOCR text recognizer."""


def _to_plain(value: Any) -> Any:
    if hasattr(value, "tolist"):
        try:
            return value.tolist()
        except Exception:
            pass
    if isinstance(value, tuple):
        return list(value)
    return value


def _extract_rec_dict(result_obj: Any) -> dict:
    """PaddleOCR 3.x TextRecognition returns Result objects whose .json may be a
    dict (not callable) depending on the installed version. Normalize both cases."""
    payload = result_obj if isinstance(result_obj, dict) else getattr(result_obj, "json", None)
    if callable(payload):
        payload = payload()
    if payload is None and hasattr(result_obj, "to_dict"):
        payload = result_obj.to_dict()
    if isinstance(payload, str):
        import json
        try:
            payload = json.loads(payload)
        except json.JSONDecodeError as exc:
            raise RecognitionError("PaddleOCR 文字识别返回了无效 JSON。") from exc
    if not isinstance(payload, dict):
        raise RecognitionError("PaddleOCR 文字识别返回了无法解析的结果对象。")
    if isinstance(payload.get("res"), dict):
        return payload["res"]
    return payload


class PaddleTextRecognizer:
    """PaddleOCR 3.x TextRecognition adapter (PP-OCRv5_server_rec).

    This is the primary, local, offline recognizer for regular printed text.
    It returns the raw recognized string and a confidence score; the caller
    decides whether to cross-check low-confidence results with a VLM.
    """

    def __init__(
        self,
        model_name: str = "PP-OCRv5_server_rec",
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
        os.environ.setdefault("PADDLE_PDX_MODEL_SOURCE", "BOS")
        # Skip the connectivity preflight once the weights are already cached,
        # which avoids a multi-second hang on every cold start.
        os.environ.setdefault("PADDLE_PDX_DISABLE_MODEL_SOURCE_CHECK", "True")
        try:
            from paddleocr import TextRecognition
        except Exception as exc:
            raise RecognitionError(
                "没有安装 PaddleOCR 文字识别依赖。\n"
                "请在项目目录的 PowerShell 中执行：\n"
                "  .\\setup_detector.ps1\n\n"
                f"详细信息：{exc}"
            ) from exc

        try:
            self._model = TextRecognition(
                model_name=self.model_name,
                device=self.device,
                engine="paddle_static",
                cpu_threads=self.cpu_threads,
                enable_mkldnn=False,
            )
        except Exception as exc:
            raise RecognitionError(
                "PaddleOCR 文字识别模型初始化失败。\n"
                "请确认允许首次运行下载 PP-OCRv5_server_rec 权重。\n"
                f"模型：{self.model_name}\n详细信息：{exc}"
            ) from exc

    def recognize(self, image_path: str | Path) -> dict:
        """Recognize a single cropped image.

        Returns {"text": str, "score": float | None, "elapsed_seconds": float}.
        An empty string means the recognizer found no readable text.
        """
        path = Path(image_path)
        if not path.is_file():
            raise RecognitionError(f"找不到图片：{path}")

        self._load()
        started = time.perf_counter()
        try:
            outputs = list(self._model.predict(str(path), batch_size=1))
            raw = _extract_rec_dict(outputs[0]) if outputs else {}
        except Exception as exc:
            raise RecognitionError(f"PaddleOCR 文字识别执行失败：{exc}") from exc
        elapsed = round(time.perf_counter() - started, 4)

        text = str(raw.get("rec_text", "") or "").strip()
        score = raw.get("rec_score")
        if score is not None:
            try:
                score = round(float(score), 5)
            except (TypeError, ValueError):
                score = None

        return {
            "text": text,
            "score": score,
            "elapsed_seconds": elapsed,
            "model_name": self.model_name,
        }


def prepare_crop_for_paddle(crop_path: str | Path) -> Path:
    """Return a grayscale PNG for the PaddleOCR recognizer.

    The recognizer normalizes its input internally, so a plain grayscale
    conversion (no aggressive contrast stretch) is safest: it keeps anti-aliased
    stroke edges intact, which matters for tiny labels. The original RGB crop is
    kept untouched for the VLM.
    """
    crop_path = Path(crop_path)
    with Image.open(crop_path) as im:
        gray = im.convert("L")

    out = crop_path.with_name(crop_path.stem + "_paddle.png")
    gray.save(out)
    return out
