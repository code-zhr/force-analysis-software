from __future__ import annotations

import csv
import json
import queue
import re
import threading
import time
from datetime import datetime
from pathlib import Path
import tkinter as tk
from tkinter import filedialog, messagebox, ttk

from PIL import Image, ImageDraw, ImageFont, ImageTk

from models.ollama_client import OllamaClient, OllamaError
from models.paddle_text_detector import PaddleTextDetector, DetectionError, draw_detection_overlay, crop_detection_regions

ROOT = Path(__file__).resolve().parent
CONFIG_PATH = ROOT / "config" / "config.json"
PROMPT_DIR = ROOT / "prompts"
TEST_IMAGE_DIR = ROOT / "test_images"
RESULT_DIR = ROOT / "results"
VIS_DIR = RESULT_DIR / "visualizations"
CROP_DIR = RESULT_DIR / "crops"

PROMPTS = {
    "文字与公式识别": PROMPT_DIR / "ocr_extract.txt",
    "结构语义理解": PROMPT_DIR / "structure_understanding.txt",
    "内铰专项识别": PROMPT_DIR / "internal_hinge_check.txt",
}

CROP_RECOGNITION_PROMPT = """你正在查看一张从结构力学教材图片中裁剪出来的小图。
请只抄录这个裁剪区域中实际清楚可见的文字、字母、数字或数学表达式。
要求：
1. 不要猜测，不要补全被遮挡或看不清的字符。
2. 保留大小写、数字、上下标和正负号，例如 qa²、M_c、2a。
3. 不要描述梁线、箭头、支座等图形。
4. 如果区域里没有可辨认文字，只回复：[无可辨认文字]
5. 只输出识别到的原文，不要解释，不要输出 JSON，不要使用 Markdown 代码块。"""


def read_config() -> dict:
    defaults = {
        "ollama_url": "http://127.0.0.1:11434",
        "default_model": "qwen3-vl:2b-instruct",
        "timeout_seconds": 900,
        "temperature": 0.1,
        "text_detector": {
            "model_name": "PP-OCRv5_server_det",
            "device": "cpu",
            "cpu_threads": 6
        }
    }
    try:
        loaded = json.loads(CONFIG_PATH.read_text(encoding="utf-8"))
        if not isinstance(loaded, dict):
            return defaults
        merged = defaults | loaded
        merged["text_detector"] = defaults["text_detector"] | loaded.get("text_detector", {})
        return merged
    except Exception:
        return defaults


def safe_filename(value: str) -> str:
    keep = "-_.()[]"
    return "".join(ch if ch.isalnum() or ch in keep else "_" for ch in value)[:90]


def save_json(data: dict, path: Path) -> Path:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(data, ensure_ascii=False, indent=2), encoding="utf-8")
    return path


def crop_prompt_result(text: str) -> str:
    value = (text or "").strip()
    value = re.sub(r"^```(?:text|json)?\s*", "", value, flags=re.IGNORECASE)
    value = re.sub(r"\s*```$", "", value)
    value = value.strip().strip('"').strip("'").strip()
    return value


class VLMTestApp:
    def __init__(self, root: tk.Tk):
        self.root = root
        self.root.title("结构力学图片视觉模型测试台 V0.2")
        self.root.geometry("1420x840")
        self.root.minsize(1120, 680)

        self.config = read_config()
        self.events: queue.Queue = queue.Queue()
        self.current_image: Path | None = None
        self.current_photo = None
        self.current_result: dict | None = None
        self.current_detection: dict | None = None
        self.detector_backend: PaddleTextDetector | None = None
        self.busy = False
        self.sample_paths = sorted(
            [p for p in TEST_IMAGE_DIR.rglob("*") if p.suffix.lower() in {".png", ".jpg", ".jpeg", ".bmp", ".webp"}],
            key=lambda p: str(p).lower(),
        )

        self.model_var = tk.StringVar(value=self.config.get("default_model", "qwen3-vl:2b-instruct"))
        self.prompt_var = tk.StringVar(value="文字与公式识别")
        self.status_var = tk.StringVar(value="就绪。先检测 Ollama；文字检测功能需要单独安装 PaddleOCR 检测依赖。")
        self.image_info_var = tk.StringVar(value="尚未选择图片")
        self.server_var = tk.StringVar(value=self.config.get("ollama_url", "http://127.0.0.1:11434"))
        self.temp_var = tk.StringVar(value=str(self.config.get("temperature", 0.1)))

        self._build_ui()
        self._load_prompt()
        self._populate_sample_list()
        self.root.after(150, self._poll_events)
        self.root.after(500, self.check_connection)

    def _build_ui(self):
        outer = ttk.Frame(self.root, padding=10)
        outer.pack(fill=tk.BOTH, expand=True)

        header = ttk.Frame(outer)
        header.pack(fill=tk.X, pady=(0, 8))
        ttk.Label(header, text="结构力学图片视觉模型测试台", font=("Microsoft YaHei UI", 18, "bold")).pack(side=tk.LEFT)
        ttk.Label(header, text="V0.2 · PaddleOCR 文字检测 + Qwen3-VL 局部识别 · 独立实验", foreground="#3973ac").pack(side=tk.LEFT, padx=16, pady=(7, 0))

        conn = ttk.LabelFrame(outer, text="本地模型服务", padding=8)
        conn.pack(fill=tk.X, pady=(0, 8))
        ttk.Label(conn, text="Ollama 地址：").pack(side=tk.LEFT)
        ttk.Entry(conn, textvariable=self.server_var, width=34).pack(side=tk.LEFT, padx=(0, 8))
        ttk.Button(conn, text="检测服务", command=self.check_connection).pack(side=tk.LEFT, padx=3)
        ttk.Button(conn, text="刷新模型列表", command=self.refresh_models).pack(side=tk.LEFT, padx=3)
        ttk.Label(conn, text="模型：").pack(side=tk.LEFT, padx=(18, 4))
        self.model_combo = ttk.Combobox(conn, textvariable=self.model_var, width=26)
        self.model_combo.pack(side=tk.LEFT, padx=3)
        ttk.Label(conn, text="温度：").pack(side=tk.LEFT, padx=(14, 4))
        ttk.Entry(conn, textvariable=self.temp_var, width=6).pack(side=tk.LEFT)
        self.connection_label = ttk.Label(conn, text="尚未检测", foreground="#a66a00")
        self.connection_label.pack(side=tk.RIGHT, padx=8)

        body = ttk.Panedwindow(outer, orient=tk.HORIZONTAL)
        body.pack(fill=tk.BOTH, expand=True)

        left = ttk.Frame(body, padding=(0, 0, 8, 0))
        right = ttk.Frame(body, padding=(8, 0, 0, 0))
        body.add(left, weight=1)
        body.add(right, weight=2)

        image_group = ttk.LabelFrame(left, text="测试图片与检测可视化", padding=8)
        image_group.pack(fill=tk.BOTH, expand=True)
        top_buttons = ttk.Frame(image_group)
        top_buttons.pack(fill=tk.X, pady=(0, 6))
        ttk.Button(top_buttons, text="打开本地图片…", command=self.choose_image).pack(side=tk.LEFT)
        ttk.Button(top_buttons, text="打开测试图片目录", command=self.open_test_dir).pack(side=tk.LEFT, padx=5)
        ttk.Label(image_group, text="内置测试集（双击载入）：").pack(anchor=tk.W)
        list_frame = ttk.Frame(image_group)
        list_frame.pack(fill=tk.X, pady=(3, 6))
        self.sample_list = tk.Listbox(list_frame, height=8, activestyle="dotbox", exportselection=False)
        sample_scroll = ttk.Scrollbar(list_frame, orient=tk.VERTICAL, command=self.sample_list.yview)
        self.sample_list.configure(yscrollcommand=sample_scroll.set)
        self.sample_list.pack(side=tk.LEFT, fill=tk.BOTH, expand=True)
        sample_scroll.pack(side=tk.RIGHT, fill=tk.Y)
        self.sample_list.bind("<Double-Button-1>", self.load_selected_sample)
        self.sample_list.bind("<<ListboxSelect>>", self._sample_selection_changed)
        self.preview = ttk.Label(image_group, text="图片预览区", anchor=tk.CENTER, relief=tk.SUNKEN)
        self.preview.pack(fill=tk.BOTH, expand=True, pady=(4, 5))
        ttk.Label(image_group, textvariable=self.image_info_var, wraplength=430).pack(fill=tk.X)

        prompt_group = ttk.LabelFrame(right, text="识别任务", padding=8)
        prompt_group.pack(fill=tk.X, pady=(0, 8))
        prompt_top = ttk.Frame(prompt_group)
        prompt_top.pack(fill=tk.X)
        ttk.Label(prompt_top, text="提示词模板：").pack(side=tk.LEFT)
        prompt_combo = ttk.Combobox(prompt_top, textvariable=self.prompt_var, values=list(PROMPTS.keys()), state="readonly", width=20)
        prompt_combo.pack(side=tk.LEFT, padx=5)
        prompt_combo.bind("<<ComboboxSelected>>", lambda _e: self._load_prompt())
        ttk.Button(prompt_top, text="重新载入模板", command=self._load_prompt).pack(side=tk.LEFT, padx=4)
        ttk.Label(prompt_group, text="提示词可在下方编辑；本次编辑只影响当前运行，不覆盖模板文件。", foreground="#666").pack(anchor=tk.W, pady=(4, 3))
        self.prompt_text = tk.Text(prompt_group, height=8, wrap=tk.WORD, font=("Microsoft YaHei UI", 9))
        self.prompt_text.pack(fill=tk.X, expand=False)

        action = ttk.Frame(right)
        action.pack(fill=tk.X, pady=(0, 8))
        self.run_button = ttk.Button(action, text="Qwen 识别整图", command=self.run_current)
        self.run_button.pack(side=tk.LEFT)
        self.batch_button = ttk.Button(action, text=f"批量测试（{len(self.sample_paths)} 张）", command=self.run_batch)
        self.batch_button.pack(side=tk.LEFT, padx=5)
        self.detect_button = ttk.Button(action, text="PaddleOCR 文字检测", command=self.run_detection)
        self.detect_button.pack(side=tk.LEFT, padx=5)
        self.hybrid_button = ttk.Button(action, text="检测 + Qwen 逐框识别", command=self.run_hybrid)
        self.hybrid_button.pack(side=tk.LEFT, padx=5)
        ttk.Button(action, text="保存当前结果副本", command=self.save_current_copy).pack(side=tk.LEFT, padx=5)
        ttk.Button(action, text="打开结果目录", command=self.open_result_dir).pack(side=tk.RIGHT)

        progress_frame = ttk.Frame(right)
        progress_frame.pack(fill=tk.X, pady=(0, 6))
        self.progress = ttk.Progressbar(progress_frame, mode="determinate", maximum=100)
        self.progress.pack(side=tk.LEFT, fill=tk.X, expand=True)
        self.progress_label = ttk.Label(progress_frame, text="0/0", width=10, anchor=tk.E)
        self.progress_label.pack(side=tk.RIGHT, padx=(8, 0))

        result_group = ttk.LabelFrame(right, text="识别 / 检测结果", padding=8)
        result_group.pack(fill=tk.BOTH, expand=True)
        self.result_text = tk.Text(result_group, wrap=tk.WORD, font=("Consolas", 10), undo=True)
        result_scroll = ttk.Scrollbar(result_group, orient=tk.VERTICAL, command=self.result_text.yview)
        self.result_text.configure(yscrollcommand=result_scroll.set)
        self.result_text.pack(side=tk.LEFT, fill=tk.BOTH, expand=True)
        result_scroll.pack(side=tk.RIGHT, fill=tk.Y)

        footer = ttk.Frame(outer)
        footer.pack(fill=tk.X, pady=(8, 0))
        ttk.Label(footer, textvariable=self.status_var, anchor=tk.W).pack(fill=tk.X)

    def _populate_sample_list(self):
        self.sample_list.delete(0, tk.END)
        for path in self.sample_paths:
            self.sample_list.insert(tk.END, path.relative_to(ROOT).as_posix())

    def _sample_selection_changed(self, _event=None):
        selection = self.sample_list.curselection()
        if selection:
            self.load_image(self.sample_paths[selection[0]])

    def load_selected_sample(self, _event=None):
        selection = self.sample_list.curselection()
        if selection:
            self.load_image(self.sample_paths[selection[0]])

    def _show_preview(self, path: Path, overlay_path: Path | None = None):
        source_path = overlay_path if overlay_path and overlay_path.is_file() else path
        with Image.open(source_path) as source:
            image = source.convert("RGB")
            image.thumbnail((500, 440))
            self.current_photo = ImageTk.PhotoImage(image)
        self.preview.configure(image=self.current_photo, text="")

    def load_image(self, path: Path):
        path = Path(path)
        if not path.is_file():
            messagebox.showerror("图片不存在", str(path))
            return
        self.current_image = path
        self.current_detection = None
        try:
            with Image.open(path) as source:
                width, height = source.size
            self._show_preview(path)
            self.image_info_var.set(f"{path.name}  |  {width} × {height}  |  {path}")
            self.status_var.set(f"已载入图片：{path.name}")
        except Exception as exc:
            self.preview.configure(image="", text="无法预览该图片")
            self.image_info_var.set(str(path))
            messagebox.showerror("图片读取失败", str(exc))

    def choose_image(self):
        path = filedialog.askopenfilename(
            title="选择结构力学图片",
            filetypes=[("图片文件", "*.png *.jpg *.jpeg *.bmp *.webp"), ("所有文件", "*.*")],
        )
        if path:
            self.load_image(Path(path))

    def _load_prompt(self):
        path = PROMPTS.get(self.prompt_var.get())
        if not path or not path.is_file():
            return
        self.prompt_text.delete("1.0", tk.END)
        self.prompt_text.insert("1.0", path.read_text(encoding="utf-8"))

    def _make_client(self) -> OllamaClient:
        url = self.server_var.get().strip() or "http://127.0.0.1:11434"
        try:
            timeout = int(self.config.get("timeout_seconds", 900))
        except Exception:
            timeout = 900
        return OllamaClient(url, timeout)

    def _get_detector(self) -> PaddleTextDetector:
        if self.detector_backend is None:
            settings = self.config.get("text_detector", {})
            self.detector_backend = PaddleTextDetector(
                model_name=settings.get("model_name", "PP-OCRv5_server_det"),
                device=settings.get("device", "cpu"),
                cpu_threads=int(settings.get("cpu_threads", 6)),
            )
        return self.detector_backend

    def check_connection(self):
        self.connection_label.configure(text="正在检测…", foreground="#a66a00")
        self.status_var.set("正在连接本机 Ollama 服务…")
        client = self._make_client()

        def worker():
            try:
                version = client.version()
                models = client.list_models()
                self.events.put(("connection", version, models, None))
            except Exception as exc:
                self.events.put(("connection", None, [], str(exc)))

        threading.Thread(target=worker, daemon=True).start()

    def refresh_models(self):
        self.check_connection()

    def _get_prompt(self) -> str:
        prompt = self.prompt_text.get("1.0", "end-1c").strip()
        if not prompt:
            raise ValueError("提示词不能为空。")
        return prompt

    def _get_temperature(self) -> float:
        try:
            value = float(self.temp_var.get())
        except ValueError as exc:
            raise ValueError("温度必须是 0 到 2 之间的数字。") from exc
        if not 0 <= value <= 2:
            raise ValueError("温度必须是 0 到 2 之间的数字。")
        return value

    def _validate_run(self, require_image: bool = True, require_prompt: bool = True) -> tuple[str, str, float]:
        if self.busy:
            raise ValueError("当前任务尚未结束，请稍候。")
        if require_image and (self.current_image is None or not self.current_image.is_file()):
            raise ValueError("请先选择一张图片。")
        model = self.model_var.get().strip()
        if not model:
            raise ValueError("请先选择 Ollama 模型。")
        prompt = self._get_prompt() if require_prompt else ""
        return model, prompt, self._get_temperature()

    def _set_busy(self, busy: bool):
        self.busy = busy
        state = tk.DISABLED if busy else tk.NORMAL
        for button in (self.run_button, self.batch_button, self.detect_button, self.hybrid_button):
            button.configure(state=state)

    def run_current(self):
        try:
            model, prompt, temperature = self._validate_run()
        except ValueError as exc:
            messagebox.showwarning("无法开始", str(exc))
            return
        image = self.current_image
        client = self._make_client()
        task_name = self.prompt_var.get()
        server_url = self.server_var.get().strip()
        self._set_busy(True)
        self.progress.configure(value=0, maximum=1)
        self.progress_label.configure(text="0/1")
        self.status_var.set(f"正在使用 {model} 识别 {image.name}…")
        self.result_text.delete("1.0", tk.END)
        self.result_text.insert(tk.END, "模型正在分析图片，请稍候……\n")

        def worker():
            started = time.perf_counter()
            try:
                result = client.chat(model, image, prompt, temperature)
                elapsed = round(time.perf_counter() - started, 3)
                record = self._build_record(image, model, prompt, result, elapsed, task_name, server_url)
                saved = self._save_record(record)
                self.events.put(("single_done", record, str(saved)))
            except Exception as exc:
                self.events.put(("task_error", str(exc)))

        threading.Thread(target=worker, daemon=True).start()

    def run_batch(self):
        try:
            model, prompt, temperature = self._validate_run(require_image=False)
        except ValueError as exc:
            messagebox.showwarning("无法开始", str(exc))
            return
        if not self.sample_paths:
            messagebox.showwarning("没有测试图片", "test_images 目录中没有找到图片。")
            return
        if not messagebox.askyesno("确认批量测试", f"将使用 {model} 和当前提示词依次测试 {len(self.sample_paths)} 张内置图片。\n\n模型首次加载可能较慢，是否继续？"):
            return
        images = list(self.sample_paths)
        client = self._make_client()
        task_name = self.prompt_var.get()
        server_url = self.server_var.get().strip()
        self._set_busy(True)
        self.progress.configure(value=0, maximum=len(images))
        self.progress_label.configure(text=f"0/{len(images)}")
        self.result_text.delete("1.0", tk.END)
        self.result_text.insert(tk.END, f"批量测试开始：{model}\n共 {len(images)} 张图片。\n\n")
        self.status_var.set("批量测试进行中，请不要关闭程序……")

        def worker():
            rows = []
            for index, image in enumerate(images, start=1):
                started = time.perf_counter()
                try:
                    result = client.chat(model, image, prompt, temperature)
                    elapsed = round(time.perf_counter() - started, 3)
                    record = self._build_record(image, model, prompt, result, elapsed, task_name, server_url)
                    saved = self._save_record(record)
                    rows.append({
                        "model": model,
                        "image": str(image.relative_to(ROOT)),
                        "status": "success",
                        "elapsed_seconds": elapsed,
                        "response_file": str(saved.relative_to(ROOT)),
                        "error": "",
                    })
                    self.events.put(("batch_item", index, len(images), image.name, record, None))
                except Exception as exc:
                    rows.append({
                        "model": model,
                        "image": str(image.relative_to(ROOT)),
                        "status": "failed",
                        "elapsed_seconds": round(time.perf_counter() - started, 3),
                        "response_file": "",
                        "error": str(exc),
                    })
                    self.events.put(("batch_item", index, len(images), image.name, None, str(exc)))
            summary = RESULT_DIR / f"batch_summary_{datetime.now().strftime('%Y%m%d_%H%M%S')}.csv"
            summary.parent.mkdir(parents=True, exist_ok=True)
            with summary.open("w", newline="", encoding="utf-8-sig") as file:
                writer = csv.DictWriter(file, fieldnames=["model", "image", "status", "elapsed_seconds", "response_file", "error"])
                writer.writeheader()
                writer.writerows(rows)
            self.events.put(("batch_done", str(summary), len(rows), sum(1 for r in rows if r["status"] == "success")))

        threading.Thread(target=worker, daemon=True).start()

    def run_detection(self):
        if self.busy:
            messagebox.showwarning("无法开始", "当前任务尚未结束，请稍候。")
            return
        if self.current_image is None or not self.current_image.is_file():
            messagebox.showwarning("缺少图片", "请先选择一张图片。")
            return
        image = self.current_image
        self._set_busy(True)
        self.progress.configure(value=0, maximum=1)
        self.progress_label.configure(text="0/1")
        self.result_text.delete("1.0", tk.END)
        self.result_text.insert(tk.END, "正在加载 PaddleOCR 文字检测模型并检测区域……\n首次运行会下载检测模型，请保持网络连接。\n")
        self.status_var.set("PaddleOCR 正在检测文字区域（CPU）……")

        def worker():
            started = time.perf_counter()
            try:
                detection = self._get_detector().detect(image)
                elapsed = round(time.perf_counter() - started, 3)
                stamp = datetime.now().strftime("%Y%m%d_%H%M%S_%f")
                vis_path = VIS_DIR / f"{stamp}_{safe_filename(image.stem)}_det.png"
                draw_detection_overlay(image, detection["items"], vis_path)
                detection["elapsed_seconds_wall_clock"] = elapsed
                detection["visualization_file"] = str(vis_path)
                saved = save_json(detection, RESULT_DIR / f"{stamp}_{safe_filename(image.stem)}_text_detection.json")
                self.events.put(("detection_done", detection, str(saved), str(vis_path)))
            except Exception as exc:
                self.events.put(("task_error", str(exc)))

        threading.Thread(target=worker, daemon=True).start()

    def run_hybrid(self):
        try:
            model, _prompt, temperature = self._validate_run(require_prompt=False)
        except ValueError as exc:
            messagebox.showwarning("无法开始", str(exc))
            return
        image = self.current_image
        client = self._make_client()
        self._set_busy(True)
        self.progress.configure(value=0, maximum=1)
        self.progress_label.configure(text="0/1")
        self.result_text.delete("1.0", tk.END)
        self.result_text.insert(tk.END, "第一步：PaddleOCR 检测文字区域……\n第二步：将每个候选区域裁剪后交给 Qwen3-VL 识别……\n首次运行可能下载检测模型；候选区域较多时会逐个推理，请耐心等待。\n")
        self.status_var.set("正在执行 PaddleOCR + Qwen3-VL 混合识别……")
        server_url = self.server_var.get().strip()

        def worker():
            started = time.perf_counter()
            try:
                detection = self._get_detector().detect(image)
                boxes = detection["items"]
                if not boxes:
                    raise DetectionError("PaddleOCR 没有检测到文字区域。可以尝试更清晰、分辨率更高的原图。")
                if len(boxes) > 40:
                    raise DetectionError(
                        f"检测到 {len(boxes)} 个候选区域，超过本版单次混合识别上限 40。"
                        "请先使用“PaddleOCR 文字检测”查看检测框，或选择局部图片测试。"
                    )
                run_id = datetime.now().strftime("%Y%m%d_%H%M%S_%f")
                crop_dir = CROP_DIR / run_id
                crop_paths = crop_detection_regions(image, boxes, crop_dir)
                items = []
                for index, (box, crop_path) in enumerate(zip(boxes, crop_paths), start=1):
                    self.events.put(("hybrid_progress", index - 1, len(boxes), f"正在识别区域 {index}/{len(boxes)}"))
                    try:
                        result = client.chat(
                            model,
                            crop_path,
                            CROP_RECOGNITION_PROMPT,
                            temperature=0.0,
                            num_predict=128,
                        )
                        recognized = crop_prompt_result(result.get("content", ""))
                        status = "recognized"
                        if not recognized or recognized in {"[无可辨认文字]", "无可辨认文字", "unknown", "Unknown"}:
                            recognized = ""
                            status = "unreadable_or_nontext"
                        error = None
                    except Exception as exc:
                        recognized = ""
                        status = "recognition_error"
                        error = str(exc)
                    items.append({
                        "region_id": box["id"],
                        "text": recognized,
                        "type": "unclassified",
                        "bbox_xyxy": box["bbox_xyxy"],
                        "bbox_1000": box["bbox_1000"],
                        "polygon_px": box["polygon_px"],
                        "detector_score": box.get("score"),
                        "crop_file": str(crop_path),
                        "status": status,
                        "error": error,
                    })
                    self.events.put(("hybrid_progress", index, len(boxes), f"已完成区域 {index}/{len(boxes)}：{recognized or status}"))

                record = {
                    "created_at": datetime.now().astimezone().isoformat(timespec="seconds"),
                    "app": "VLM-Test",
                    "app_version": "0.2",
                    "task": "paddle_text_detection_plus_qwen_crop_recognition",
                    "image": str(image),
                    "image_size": detection["image_size"],
                    "detector": detection["detector"],
                    "recognizer": {"provider": "Ollama local API", "model": model},
                    "elapsed_seconds_wall_clock": round(time.perf_counter() - started, 3),
                    "detected_region_count": len(boxes),
                    "items": items,
                    "notes": [
                        "bbox_1000 来自 PaddleOCR 文字检测模型，不是 Qwen 自行估计。",
                        "Qwen 只识别裁剪区域内的文字；type 暂不自动分类。",
                        "检测框可能包含图形或多个字符，必须人工核对。",
                        "本结果是 OCR 中间数据，不是 RodStudioCpp 可直接导入的结构模型 JSON。"
                    ]
                }
                vis_path = VIS_DIR / f"{run_id}_{safe_filename(image.stem)}_hybrid.png"
                draw_detection_overlay(image, boxes, vis_path, recognized_items=items)
                record["visualization_file"] = str(vis_path)
                saved = save_json(record, RESULT_DIR / f"{run_id}_{safe_filename(image.stem)}_hybrid_ocr.json")
                self.events.put(("hybrid_done", record, str(saved), str(vis_path)))
            except Exception as exc:
                self.events.put(("task_error", str(exc)))

        threading.Thread(target=worker, daemon=True).start()

    def _build_record(self, image: Path, model: str, prompt: str, result: dict, elapsed: float,
                      task_name: str, server_url: str) -> dict:
        return {
            "created_at": datetime.now().astimezone().isoformat(timespec="seconds"),
            "app": "VLM-Test",
            "app_version": "0.2",
            "provider": "Ollama local API",
            "server_url": server_url,
            "model": model,
            "task": task_name,
            "image": str(image),
            "prompt": prompt,
            "elapsed_seconds_wall_clock": elapsed,
            "model_total_seconds": result.get("total_seconds"),
            "model_load_seconds": result.get("load_seconds"),
            "generated_tokens": result.get("eval_count"),
            "response_text": result.get("content", ""),
            "raw_response": result.get("raw_response", {}),
        }

    def _save_record(self, record: dict) -> Path:
        RESULT_DIR.mkdir(parents=True, exist_ok=True)
        timestamp = datetime.now().strftime("%Y%m%d_%H%M%S_%f")
        image_name = safe_filename(Path(record["image"]).stem)
        model_name = safe_filename(record.get("model", "model").replace(":", "_"))
        output = RESULT_DIR / f"{timestamp}_{model_name}_{image_name}.json"
        return save_json(record, output)

    def save_current_copy(self):
        if not self.current_result:
            messagebox.showinfo("没有结果", "请先完成一次识别或检测。")
            return
        path = filedialog.asksaveasfilename(
            title="另存识别结果",
            defaultextension=".json",
            filetypes=[("JSON 文件", "*.json")],
            initialfile=Path(self.current_result.get("image", "result")).stem + "_result.json",
        )
        if path:
            save_json(self.current_result, Path(path))
            self.status_var.set(f"结果副本已保存：{path}")

    def open_test_dir(self):
        self._open_folder(TEST_IMAGE_DIR)

    def open_result_dir(self):
        RESULT_DIR.mkdir(parents=True, exist_ok=True)
        self._open_folder(RESULT_DIR)

    @staticmethod
    def _open_folder(path: Path):
        try:
            import os
            os.startfile(str(path))
        except Exception as exc:
            messagebox.showerror("无法打开目录", str(exc))

    def _poll_events(self):
        try:
            while True:
                event = self.events.get_nowait()
                kind = event[0]
                if kind == "connection":
                    _, version, models, error = event
                    if error:
                        self.connection_label.configure(text="未连接", foreground="#b22222")
                        self.status_var.set(error)
                    else:
                        self.connection_label.configure(text=f"已连接 · Ollama {version}", foreground="#16803c")
                        names = [m.get("name", "") for m in models if m.get("name")]
                        self.model_combo["values"] = names
                        if names and self.model_var.get() not in names:
                            preferred = next((n for n in names if n == "qwen3-vl:2b-instruct"), None)
                            if preferred is None:
                                preferred = next((n for n in names if n.startswith("qwen3-vl:2b")), names[0])
                            self.model_var.set(preferred)
                        if names:
                            self.status_var.set(f"Ollama 已连接，检测到 {len(names)} 个本地模型。当前模型：{self.model_var.get()}")
                        else:
                            self.status_var.set("Ollama 已连接，但尚未下载模型。请先执行 ollama pull qwen3-vl:2b-instruct。")
                elif kind == "single_done":
                    _, record, saved = event
                    self.current_result = record
                    self.result_text.delete("1.0", tk.END)
                    self.result_text.insert(tk.END, record["response_text"])
                    self.progress.configure(value=1, maximum=1)
                    self.progress_label.configure(text="1/1")
                    self.status_var.set(f"整图识别完成，结果已保存：{saved}")
                    self._set_busy(False)
                elif kind == "detection_done":
                    _, record, saved, vis_path = event
                    self.current_result = record
                    self.current_detection = record
                    self.current_image = Path(record["image"])
                    self._show_preview(self.current_image, Path(vis_path))
                    self.result_text.delete("1.0", tk.END)
                    self.result_text.insert(tk.END, json.dumps(record, ensure_ascii=False, indent=2))
                    self.progress.configure(value=1, maximum=1)
                    self.progress_label.configure(text="1/1")
                    self.status_var.set(f"文字检测完成：{len(record['items'])} 个候选框。结果：{saved}")
                    self._set_busy(False)
                elif kind == "hybrid_progress":
                    _, index, total, message = event
                    self.progress.configure(value=index, maximum=max(1, total))
                    self.progress_label.configure(text=f"{index}/{total}")
                    self.status_var.set(message)
                elif kind == "hybrid_done":
                    _, record, saved, vis_path = event
                    self.current_result = record
                    self.current_detection = record
                    self.current_image = Path(record["image"])
                    if vis_path and Path(vis_path).is_file():
                        self._show_preview(self.current_image, Path(vis_path))
                    else:
                        self._show_preview(self.current_image)
                    self.result_text.delete("1.0", tk.END)
                    self.result_text.insert(tk.END, json.dumps(record, ensure_ascii=False, indent=2))
                    self.progress.configure(value=record["detected_region_count"], maximum=max(1, record["detected_region_count"]))
                    self.progress_label.configure(text=f"{record['detected_region_count']}/{record['detected_region_count']}")
                    recognized = sum(1 for item in record["items"] if item["status"] == "recognized")
                    self.status_var.set(f"混合识别完成：识别到 {recognized}/{record['detected_region_count']} 个候选区域。结果：{saved}")
                    self._set_busy(False)
                elif kind == "task_error":
                    _, error = event
                    self.result_text.delete("1.0", tk.END)
                    self.result_text.insert(tk.END, "任务失败：\n" + error)
                    self.status_var.set("任务失败。请查看错误信息。")
                    self._set_busy(False)
                    messagebox.showerror("任务失败", error)
                elif kind == "batch_item":
                    _, index, total, name, record, error = event
                    self.progress.configure(value=index)
                    self.progress_label.configure(text=f"{index}/{total}")
                    if record:
                        text = record["response_text"]
                        self.result_text.insert(tk.END, f"\n{'='*72}\n[{index}/{total}] {name}\n耗时：{record['elapsed_seconds_wall_clock']} 秒\n{'='*72}\n{text}\n")
                        self.current_result = record
                    else:
                        self.result_text.insert(tk.END, f"\n[{index}/{total}] {name}\n失败：{error}\n")
                    self.result_text.see(tk.END)
                    self.status_var.set(f"批量测试：{index}/{total} · {name}")
                elif kind == "batch_done":
                    _, summary, total, success = event
                    self._set_busy(False)
                    self.status_var.set(f"批量测试完成：成功 {success}/{total}。汇总：{summary}")
                    messagebox.showinfo("批量测试完成", f"成功：{success}/{total}\n汇总文件：\n{summary}")
        except queue.Empty:
            pass
        self.root.after(150, self._poll_events)


def main():
    RESULT_DIR.mkdir(parents=True, exist_ok=True)
    VIS_DIR.mkdir(parents=True, exist_ok=True)
    CROP_DIR.mkdir(parents=True, exist_ok=True)
    root = tk.Tk()
    try:
        from tkinter import font
        default_font = font.nametofont("TkDefaultFont")
        default_font.configure(family="Microsoft YaHei UI", size=9)
    except Exception:
        pass
    VLMTestApp(root)
    root.mainloop()


if __name__ == "__main__":
    main()
