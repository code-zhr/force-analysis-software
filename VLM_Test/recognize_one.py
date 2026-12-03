"""Single-image desktop bridge. Keeps the standalone V0.3 entry points intact."""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import sys
import tempfile
from urllib.parse import urlparse

ROOT = Path(__file__).resolve().parent


def main(argv=None):
    parser = argparse.ArgumentParser(description="Local V0.3 OCR bridge for RodStudio")
    parser.add_argument("--image", type=Path)
    parser.add_argument("--output", type=Path)
    parser.add_argument("--work-dir", type=Path)
    parser.add_argument("--config", type=Path, default=ROOT / "config/config_v03.json")
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args(argv)
    try:
        from models.ocr_pipeline import V03Pipeline
        pipeline = V03Pipeline(args.config)
        config = pipeline.config
        endpoint = urlparse(config["ollama_url"])
        if endpoint.scheme != "http" or endpoint.hostname not in {"127.0.0.1", "localhost", "::1"}:
            raise ValueError("Ollama 地址必须是本机 HTTP 地址。")
        if config["ollama_model"] != "qwen3-vl:2b-instruct":
            raise ValueError("本次集成使用 qwen3-vl:2b-instruct，请检查配置。")
        if args.check:
            from run_v03 import check_runtime
            _, problems = check_runtime(args.config)
            for problem in problems:
                print(problem, file=sys.stderr, flush=True)
            return 2 if problems else 0
        if args.image is None or args.output is None:
            parser.error("--image and --output are required")
        image, output = args.image.resolve(), args.output.resolve()
        if image == output or not image.is_file():
            raise ValueError("输入图片不存在，或输出路径与原图相同。")
        output.parent.mkdir(parents=True, exist_ok=True)
        work = args.work_dir or output.parent
        source_hash = hashlib.sha256(image.read_bytes()).hexdigest()
        print("正在运行本地 PaddleOCR / Qwen；首次加载模型可能需要较长时间。", flush=True)
        record = pipeline.run(image, work)
        if hashlib.sha256(image.read_bytes()).hexdigest() != source_hash:
            raise ValueError("识别期间原图发生变化，请重新识别。")
        record["source_sha256"] = source_hash
        fd, temporary = tempfile.mkstemp(prefix=".ocr-", suffix=".json", dir=output.parent)
        try:
            with os.fdopen(fd, "w", encoding="utf-8") as stream:
                json.dump(record, stream, ensure_ascii=False, indent=2, allow_nan=False)
            os.replace(temporary, output)
        finally:
            if os.path.exists(temporary):
                os.unlink(temporary)
        count = record.get("summary", {}).get("recognition_error", 0)
        print(f"OCR 结果已保存：{output}；后端错误区域：{count}", flush=True)
        return 1 if count else 0
    except Exception as exc:
        print(f"本地 OCR 失败：{exc}", file=sys.stderr, flush=True)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
