"""V0.3 headless OCR regression runner.

Runs the V0.3 pipeline on the eight built-in test images, saves per-image
JSON + crops + visualizations under results_v03/, evaluates each image against
the manual ground-truth token list, and writes a V0.2 vs V0.3 comparison.

Usage:
    .venv\\Scripts\\python.exe run_v03.py
"""

from __future__ import annotations

import argparse
import importlib
import importlib.metadata
import importlib.util
import json
import os
import sys
import time
import zipfile
from datetime import datetime
from pathlib import Path

from evaluation.evaluate import evaluate_image, load_ground_truth

ROOT = Path(__file__).resolve().parent
TEST_IMAGE_DIR = ROOT / "test_images"
RESULT_V03_DIR = ROOT / "results_v03"
RESULT_V02_DIR = ROOT / "results"
GT_PATH = ROOT / "evaluation" / "ground_truth_v03.json"
CONFIG_PATH = ROOT / "config" / "config_v03.json"
BASELINE_ZIP = ROOT / "VLM_Test_V0.2_test_baseline.zip"

# image stem -> relative path, in a stable order
IMAGES = [
    ("sample_01_simply_supported", "baseline/sample_01_simply_supported.jpg"),
    ("sample_02_overhanging_beam", "baseline/sample_02_overhanging_beam.jpg"),
    ("sample_03_point_and_uniform", "baseline/sample_03_point_and_uniform.jpg"),
    ("sample_04_cantilever", "baseline/sample_04_cantilever.jpg"),
    ("hinge_01_book065_pdf078", "internal_hinge/hinge_01_book065_pdf078.png"),
    ("hinge_02_book101_pdf114", "internal_hinge/hinge_02_book101_pdf114.png"),
    ("simple_hinge_03_book181_fig7_44f", "internal_hinge/simple_hinge_03_book181_fig7_44f.png"),
    ("simple_hinge_05_nptel_example5_2", "internal_hinge/simple_hinge_05_nptel_example5_2.png"),
]


def find_v02_record(stem: str) -> dict | None:
    """Return the latest V0.2 hybrid OCR record for a given image stem."""
    candidates = sorted(
        [p for p in RESULT_V02_DIR.glob(f"*{stem}_hybrid_ocr.json")],
        key=lambda p: p.name,
    )
    if candidates:
        return json.loads(candidates[-1].read_text(encoding="utf-8-sig"))
    if BASELINE_ZIP.is_file():
        with zipfile.ZipFile(BASELINE_ZIP) as archive:
            names = sorted(
                name for name in archive.namelist()
                if Path(name.replace("\\", "/")).name.endswith(f"_{stem}_hybrid_ocr.json")
            )
            if names:
                return json.loads(archive.read(names[-1]).decode("utf-8-sig"))
    return None


def v02_to_items(record: dict) -> list[dict]:
    items = []
    for it in record.get("items", []):
        items.append({
            "status": it.get("status", "recognized"),
            "cleaned_text": it.get("text", ""),
            "paddle_raw": {},
            "qwen_raw": {},
        })
    return items


def check_runtime(config_path: Path):
    """Validate local runtime without downloading weights or running inference."""
    problems = []
    print(f"Python: {sys.version.split()[0]} ({sys.executable})", flush=True)
    if sys.version_info < (3, 10):
        problems.append("源码要求 Python 3.10 或以上；建议使用交接文档中的 Python 3.12。")
    for module, distribution in (
        ("PIL", "Pillow"), ("numpy", "numpy"),
        ("paddle", "paddlepaddle"), ("paddleocr", "paddleocr"),
    ):
        if importlib.util.find_spec(module) is None:
            problems.append(f"缺少 {distribution}；请先运行 setup.ps1 和 setup_detector.ps1。")
        else:
            try:
                version = importlib.metadata.version(distribution)
            except importlib.metadata.PackageNotFoundError:
                version = "unknown"
            print(f"  {distribution}: {version}", flush=True)
    for path in [config_path, GT_PATH] + [TEST_IMAGE_DIR / rel for _stem, rel in IMAGES]:
        if not path.is_file():
            problems.append(f"缺少项目文件：{path}")
    if problems:
        return None, problems

    os.environ.setdefault("PADDLE_PDX_MODEL_SOURCE", "BOS")
    os.environ.setdefault("PADDLE_PDX_DISABLE_MODEL_SOURCE_CHECK", "True")
    try:
        # Imports catch DLL / ABI errors which a presence check alone misses.
        importlib.import_module("paddle")
        paddleocr = importlib.import_module("paddleocr")
        if not all(hasattr(paddleocr, name) for name in ("TextDetection", "TextRecognition")):
            raise RuntimeError("当前 PaddleOCR 不包含 TextDetection / TextRecognition")
        from models.ocr_pipeline import V03Pipeline
        pipeline = V03Pipeline(config_path)
    except Exception as exc:
        return None, [f"依赖或配置初始化失败：{exc}"]

    if pipeline.config["recognition"]["use_qwen"]:
        from models.ollama_client import OllamaClient
        try:
            client = OllamaClient(pipeline.config["ollama_url"], timeout=5)
            models = client.list_models()
            names = {model.get("name") or model.get("model") for model in models}
            expected = pipeline.config["ollama_model"]
            if expected not in names:
                problems.append(f"Ollama 未安装配置中的模型 {expected}；请先在本机准备该模型。")
            else:
                print(f"  Ollama model: {expected}", flush=True)
        except Exception as exc:
            problems.append(f"本地 Ollama 检查失败：{exc}")
    return pipeline, problems


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description="V0.3.1 本地 OCR 八图回归与运行环境检查")
    parser.add_argument("--check", action="store_true", help="只检查文件、依赖和本地 Ollama，不执行模型推理")
    parser.add_argument("--config", type=Path, default=CONFIG_PATH, help="V0.3 配置文件路径")
    args = parser.parse_args(argv)
    pipeline, problems = check_runtime(args.config)
    if problems:
        for problem in problems:
            print(f"[FAIL] {problem}", file=sys.stderr, flush=True)
        return 2
    if args.check:
        print("环境检查通过。尚未验证模型权重加载、真实 OCR 结果或识别速度。", flush=True)
        return 0
    try:
        ground_truth = load_ground_truth(GT_PATH)
    except (OSError, ValueError, KeyError) as exc:
        print(f"[FAIL] 无法读取文字基准：{exc}", file=sys.stderr)
        return 2
    RESULT_V03_DIR.mkdir(parents=True, exist_ok=True)
    run_id = datetime.now().strftime("%Y%m%d_%H%M%S_%f")

    per_image = []
    total_started = time.perf_counter()

    for stem, rel in IMAGES:
        image_path = TEST_IMAGE_DIR / rel
        print(f"\n=== {stem} ===", flush=True)
        started = time.perf_counter()
        try:
            record = pipeline.run(image_path, RESULT_V03_DIR, run_id=run_id)
            record["ground_truth"] = ground_truth.get(stem, [])
            elapsed = record["elapsed_seconds_wall_clock"]
            out_json = RESULT_V03_DIR / f"{run_id}_{stem}_hybrid_ocr_v03.json"
            out_json.write_text(json.dumps(record, ensure_ascii=False, indent=2), encoding="utf-8")

            metrics = evaluate_image(record["items"], ground_truth.get(stem, []))
            print(f"  regions={record['detected_region_count']} elapsed={elapsed}s "
                  f"summary={record['summary']}", flush=True)
            print(f"  metrics={metrics}", flush=True)
            per_image.append({
                "image": stem,
                "elapsed_seconds": elapsed,
                "detected_region_count": record["detected_region_count"],
                "summary": record["summary"],
                "backend_error_count": record["summary"].get("recognition_error", 0),
                "metrics": metrics,
                "result_file": str(out_json.relative_to(ROOT)),
            })
        except Exception as exc:
            print(f"  FAILED: {exc}", flush=True)
            per_image.append({
                "image": stem,
                "elapsed_seconds": round(time.perf_counter() - started, 3),
                "error": str(exc),
                "metrics": {"gt_count": len(ground_truth.get(stem, [])),
                            "confident_found": 0, "review_found": 0,
                            "missed": len(ground_truth.get(stem, [])), "recall": 0.0,
                            "confident_recall": 0.0},
            })

    total_elapsed = round(time.perf_counter() - total_started, 3)

    # --- V0.2 baseline evaluation -------------------------------------------
    v02_per_image = []
    for stem, _rel in IMAGES:
        try:
            v02 = find_v02_record(stem)
        except (OSError, ValueError, zipfile.BadZipFile) as exc:
            v02_per_image.append({"image": stem, "metrics": None, "note": f"V0.2 基线读取失败：{exc}"})
            continue
        gt = ground_truth.get(stem, [])
        if v02 is None:
            v02_per_image.append({"image": stem, "metrics": None, "note": "no V0.2 record found"})
            continue
        items = v02_to_items(v02)
        metrics = evaluate_image(items, gt)
        v02_per_image.append({
            "image": stem,
            "metrics": metrics,
            "elapsed_seconds": v02.get("elapsed_seconds_wall_clock"),
            "detected_region_count": v02.get("detected_region_count"),
        })

    summary = {
        "created_at": datetime.now().astimezone().isoformat(timespec="seconds"),
        "app": "VLM-Test",
        "app_version": "0.3.1",
        "total_elapsed_seconds": total_elapsed,
        "per_image": per_image,
        "v02_baseline": v02_per_image,
        "ground_truth_file": str(GT_PATH.relative_to(ROOT)),
    }
    summary["failed_image_count"] = sum(bool(p.get("error") or p.get("backend_error_count")) for p in per_image)
    (RESULT_V03_DIR / f"summary_v03.json").write_text(
        json.dumps(summary, ensure_ascii=False, indent=2), encoding="utf-8"
    )

    write_comparison(summary, RESULT_V03_DIR / f"comparison_v02_v03_{run_id}.md")
    print(f"\nDone. Total elapsed {total_elapsed}s. Summary -> results_v03/summary_v03.json", flush=True)
    return 1 if summary["failed_image_count"] else 0


def _sum(metric_list, key):
    return sum(m.get(key, 0) for m in metric_list if m)


def write_comparison(summary: dict, path: Path) -> None:
    v03 = [p["metrics"] for p in summary["per_image"] if p.get("metrics")]
    v02 = [p["metrics"] for p in summary["v02_baseline"] if p.get("metrics")]

    lines: list[str] = []
    lines.append("# V0.2 vs V0.3.1 OCR 对比报告")
    lines.append("")
    lines.append(f"- 生成时间：{summary['created_at']}")
    lines.append(f"- V0.3 八图总耗时：{summary['total_elapsed_seconds']} 秒")
    lines.append("")
    lines.append("## 总体指标（严格文本匹配，一框最多命中一次）")
    lines.append("")
    lines.append("保留大小写、正负号、小数点及上下标；仅统一空白和全角形式。review 命中只表示存在待审核候选。")
    lines.append("本指标不检查空间位置，也不统计误检精确率；不能当成自动建模准确率。历史 V0.3 报告使用不同口径，不能直接比较其分数。")
    lines.append(f"本次失败图片数：{summary.get('failed_image_count', 0)}。V0.2 可读取基线图片数：{len(v02)} / {len(summary['v02_baseline'])}。")
    lines.append("")
    lines.append("| 指标 | V0.2（Qwen 逐框） | V0.3（PaddleOCR+Qwen 交叉） |")
    lines.append("|---|---:|---:|")

    gt_total_v03 = _sum(v03, "gt_count")
    gt_total_v02 = _sum(v02, "gt_count")
    lines.append(f"| 基准文字数 | {gt_total_v02} | {gt_total_v03} |")
    lines.append(f"| 自动接受命中（recognized） | {_sum(v02, 'confident_found')} | {_sum(v03, 'confident_found')} |")
    lines.append(f"| 待审核命中（review） | — | {_sum(v03, 'review_found')} |")
    lines.append(f"| 命中合计（confident+review） | {_sum(v02, 'confident_found')} | {_sum(v03, 'confident_found') + _sum(v03, 'review_found')} |")
    lines.append(f"| 漏检/错识 | {gt_total_v02 - _sum(v02, 'confident_found')} | {_sum(v03, 'missed')} |")
    lines.append(f"| 召回率（含待审核） | {round(_sum(v02,'confident_found')/max(1,gt_total_v02),3)} | {round((_sum(v03,'confident_found')+_sum(v03,'review_found'))/max(1,gt_total_v03),3)} |")
    lines.append("")
    lines.append("> 说明：V0.2 只有 Qwen 单引擎，无 confidence/review 区分，其命中即“recognized”。")
    lines.append("> V0.3 的 review 项已标记待人工审核，并保留 PaddleOCR/Qwen 双份原始输出。")
    lines.append("")
    lines.append("## 逐图对比")
    lines.append("")
    lines.append("| 图片 | V0.2 命中 | V0.3 自动接受 | V0.3 待审核 | V0.3 漏检 | V0.3 耗时(s) |")
    lines.append("|---|---:|---:|---:|---:|---:|")
    for p in summary["per_image"]:
        m = p.get("metrics") or {}
        v02m = next((b["metrics"] for b in summary["v02_baseline"] if b["image"] == p["image"]), None) or {}
        v02_hit = v02m.get("confident_found", "—")
        lines.append(
            f"| {p['image']} | {v02_hit} | {m.get('confident_found',0)} | {m.get('review_found',0)} "
            f"| {m.get('missed',0)} | {p.get('elapsed_seconds','—')} |"
        )
    lines.append("")
    lines.append("## 运行与指标说明")
    lines.append("")
    lines.append("1. 每张图的裁剪文件分别保存在 crops/<run_id>/<image_stem>/，防止八图互相覆盖。")
    lines.append("2. 数学表达式使用配置中的 math_markers 触发交叉核验；关闭 Qwen 时可疑结果交由人工审核。")
    lines.append("3. V0.2 基线优先读取 results/；不存在时直接读取随包附带的基线 ZIP，无需手动解压。")
    lines.append("4. 本报告中的耗时来自本次运行，不预设识别成功率或速度。")
    for p in summary["per_image"]:
        if p.get("error") or p.get("backend_error_count"):
            lines.append(f"- 运行错误 {p['image']}：{p.get('error') or str(p['backend_error_count']) + ' 个区域识别后端失败'}")
    path.write_text("\n".join(lines), encoding="utf-8")


if __name__ == "__main__":
    raise SystemExit(main())
