"""Text-only recall, with exact matching and one match per detected region.

Strict matching preserves case, signs, decimal points and super/subscripts.
Review hits mean a candidate is available for a human; they are not automatic
recognition successes. No spatial correctness or precision is measured here.
The original normalize_token remains available for reading historical scores.
"""

from __future__ import annotations

import json
import re
from pathlib import Path

_SUP = str.maketrans("²³⁴⁰¹⁵⁶⁷⁸⁹", "2340156789")

_FULLWIDTH = {i: i - 0xFEE0 for i in range(0xFF01, 0xFF5F)}
_FULLWIDTH[0x3000] = 0x20


def normalize_token(value: str) -> str:
    """Legacy V0.3 normalization; do not use for new strict metrics."""
    s = str(value or "").lower()
    s = s.translate(_FULLWIDTH)
    s = s.translate(_SUP)
    for ch in (" ", "\t", "\n", "\r", "_", ".", ":", "：", " ", " "):
        s = s.replace(ch, "")
    return s


def strict_normalize_token(value: str) -> str:
    value = str(value or "").translate(_FULLWIDTH).replace("−", "-")
    return re.sub(r"\s+", "", value)


METRIC_VERSION = "0.3.1-exact-one-region-one-hit"


def evaluate_image(items: list[dict], gt_tokens: list[str]) -> dict:
    gt_norm = [strict_normalize_token(t) for t in gt_tokens]

    regions: list[tuple[str, set[str]]] = []
    for it in items:
        status = it.get("status")
        if status in ("non_text", "unreadable_or_nontext", "recognition_error"):
            continue
        cleaned = strict_normalize_token(it.get("cleaned_text", ""))
        if status == "recognized":
            if cleaned:
                regions.append(("recognized", {cleaned}))
        elif status == "review_needed":
            # A human reviewing the region sees all three candidate readings.
            candidates = {
                cleaned,
                strict_normalize_token((it.get("paddle_raw") or {}).get("text", "")),
                strict_normalize_token((it.get("qwen_raw") or {}).get("text", "")),
            }
            if candidates - {""}:
                regions.append(("review_needed", candidates - {""}))

    confident_found: list[str] = []
    review_found: list[str] = []
    missed: list[str] = []

    # Match whole regions to individual GT tokens. Augmenting paths prevent
    # an ambiguous {A, B} region from stealing A from an {A}-only region.
    # Process recognized regions first to retain automatic hits when possible.
    token_owner: dict[int, int] = {}

    def assign(region_index: int, visited: set[int]) -> bool:
        for token_index, token in enumerate(gt_norm):
            if token not in regions[region_index][1] or token_index in visited:
                continue
            visited.add(token_index)
            owner = token_owner.get(token_index)
            if owner is None or assign(owner, visited):
                token_owner[token_index] = region_index
                return True
        return False

    for status in ("recognized", "review_needed"):
        for index, (region_status, _candidates) in enumerate(regions):
            if region_status == status:
                assign(index, set())

    for index, token in enumerate(gt_norm):
        owner = token_owner.get(index)
        if owner is None:
            missed.append(token)
        elif regions[owner][0] == "recognized":
            confident_found.append(token)
        else:
            review_found.append(token)

    return {
        "metric_version": METRIC_VERSION,
        "gt_count": len(gt_norm),
        "confident_found": len(confident_found),
        "review_found": len(review_found),
        "missed": len(missed),
        "missed_tokens": missed,
        "recall": round((len(confident_found) + len(review_found)) / max(1, len(gt_norm)), 4),
        "confident_recall": round(len(confident_found) / max(1, len(gt_norm)), 4),
    }


def load_ground_truth(path: Path) -> dict:
    data = json.loads(path.read_text(encoding="utf-8"))
    return data["images"]
