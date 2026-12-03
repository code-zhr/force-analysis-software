from __future__ import annotations

import base64
import json
import urllib.error
import urllib.request
from pathlib import Path
from typing import Any


class OllamaError(RuntimeError):
    """A readable error raised when the local Ollama service cannot be used."""


class OllamaClient:
    def __init__(self, base_url: str = "http://127.0.0.1:11434", timeout: int = 900):
        self.base_url = base_url.rstrip("/")
        self.timeout = timeout

    def _request(self, path: str, payload: dict[str, Any] | None = None) -> dict[str, Any]:
        url = f"{self.base_url}{path}"
        data = None if payload is None else json.dumps(payload, ensure_ascii=False).encode("utf-8")
        headers = {"Content-Type": "application/json"} if data is not None else {}
        request = urllib.request.Request(url, data=data, headers=headers, method="GET" if data is None else "POST")
        try:
            with urllib.request.urlopen(request, timeout=self.timeout) as response:
                body = response.read().decode("utf-8", errors="replace")
                return json.loads(body) if body else {}
        except urllib.error.HTTPError as exc:
            detail = exc.read().decode("utf-8", errors="replace")
            raise OllamaError(f"Ollama 返回 HTTP {exc.code}: {detail[:1200]}") from exc
        except urllib.error.URLError as exc:
            reason = getattr(exc, "reason", exc)
            raise OllamaError(
                "连接不到本机 Ollama 服务。请先启动 Ollama，并确认地址为 "
                f"{self.base_url}。详细信息：{reason}"
            ) from exc
        except TimeoutError as exc:
            raise OllamaError(f"等待本地模型响应超时（{self.timeout} 秒）。可尝试较小模型或缩小图片。") from exc
        except json.JSONDecodeError as exc:
            raise OllamaError("Ollama 返回的内容不是有效 JSON。") from exc

    def version(self) -> str:
        data = self._request("/api/version")
        return str(data.get("version", "未知版本"))

    def list_models(self) -> list[dict[str, Any]]:
        data = self._request("/api/tags")
        return data.get("models", []) or []

    def chat(
        self,
        model: str,
        image_path: str | Path,
        prompt: str,
        temperature: float = 0.1,
        num_predict: int = 2500,
    ) -> dict[str, Any]:
        path = Path(image_path)
        if not path.is_file():
            raise OllamaError(f"图片不存在：{path}")
        image_b64 = base64.b64encode(path.read_bytes()).decode("ascii")
        payload = {
            "model": model,
            "messages": [
                {
                    "role": "user",
                    "content": prompt,
                    "images": [image_b64],
                }
            ],
            "stream": False,
            "keep_alive": "5m",
            "options": {
                "temperature": temperature,
                "num_predict": int(num_predict),
            },
        }
        data = self._request("/api/chat", payload)
        message = data.get("message", {}) or {}
        content = message.get("content", "")
        if not content:
            thinking = message.get("thinking", "")
            if thinking:
                raise OllamaError(
                    "模型没有返回最终正文，只有 thinking 思考字段。"
                    "请确认选择的是 qwen3-vl:2b-instruct 等 Instruct 模型，而不是 thinking 版本。"
                    f"\n原始响应摘要：{json.dumps(data, ensure_ascii=False)[:1000]}"
                )
            raise OllamaError(f"模型没有返回正文。原始响应：{json.dumps(data, ensure_ascii=False)[:1000]}")
        total_ns = data.get("total_duration")
        load_ns = data.get("load_duration")
        eval_count = data.get("eval_count")
        return {
            "model": model,
            "content": content,
            "total_seconds": round(total_ns / 1_000_000_000, 3) if isinstance(total_ns, (int, float)) else None,
            "load_seconds": round(load_ns / 1_000_000_000, 3) if isinstance(load_ns, (int, float)) else None,
            "eval_count": eval_count,
            "raw_response": data,
        }
