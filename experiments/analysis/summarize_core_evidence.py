#!/usr/bin/env python3
"""
Summarize short-cycle core evidence for InferLoop paper claims.

Inputs:
  --base-dir: output directory created by run_short_cycle_core.sh

Outputs:
  - core_evidence_summary.json
  - core_evidence_summary.txt
"""

from __future__ import annotations

import argparse
import csv
import json
import re
from pathlib import Path
from typing import Dict, List, Optional


CLIFF_DEFERRALS_RE = re.compile(r"cliffDeferrals=(\d+)")
CLIFF_EPISODES_RE = re.compile(r"cliffEpisodes=(\d+)")
PREEMPTIONS_RE = re.compile(r"preemptions=(\d+)")
QUEUED_JOBS_RE = re.compile(r"queuedJobs=(\d+)")


def read_csv(path: Path) -> List[Dict[str, str]]:
    if not path.exists():
        return []
    with path.open("r", encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f))


def to_int(row: Dict[str, str], key: str, default: int = 0) -> int:
    try:
        return int(float(row.get(key, str(default))))
    except Exception:
        return default


def first_rate(rows: List[Dict[str, str]], predicate) -> Optional[int]:
    ordered = sorted(rows, key=lambda r: to_int(r, "rate_rps", 0))
    for r in ordered:
        if predicate(r):
            return to_int(r, "rate_rps", 0)
    return None


def summarize_vllm(vllm_summary_csv: Path) -> Dict[str, object]:
    rows = read_csv(vllm_summary_csv)
    preempt_tipping = first_rate(rows, lambda r: to_int(r, "preempted", 0) > 0)
    fail_tipping = first_rate(rows, lambda r: to_int(r, "failures", 0) > 0)
    return {
        "rows": rows,
        "preempt_tipping_rate": preempt_tipping,
        "failure_tipping_rate": fail_tipping,
    }


def parse_stat_log(log_path: Path) -> Dict[str, int]:
    out = {
        "max_cliff_deferrals": 0,
        "max_cliff_episodes": 0,
        "max_preemptions": 0,
        "max_queued_jobs": 0,
    }
    if not log_path.exists():
        return out
    text = log_path.read_text(encoding="utf-8", errors="ignore")
    for m in CLIFF_DEFERRALS_RE.finditer(text):
        out["max_cliff_deferrals"] = max(out["max_cliff_deferrals"], int(m.group(1)))
    for m in CLIFF_EPISODES_RE.finditer(text):
        out["max_cliff_episodes"] = max(out["max_cliff_episodes"], int(m.group(1)))
    for m in PREEMPTIONS_RE.finditer(text):
        out["max_preemptions"] = max(out["max_preemptions"], int(m.group(1)))
    for m in QUEUED_JOBS_RE.finditer(text):
        out["max_queued_jobs"] = max(out["max_queued_jobs"], int(m.group(1)))
    return out


def summarize_inferloop_mode(mode_dir: Path) -> Dict[str, object]:
    summary_csv = mode_dir / "inferloop_cloud_sweep_summary.csv"
    rows = read_csv(summary_csv)
    preempt_tipping = first_rate(rows, lambda r: to_int(r, "preempted", 0) > 0)

    stat_logs = sorted(mode_dir.glob("diag_rate_*/rate_*_server*_server_stat_log.log"))
    max_cliff_deferrals = 0
    max_cliff_episodes = 0
    max_preemptions = 0
    max_queued_jobs = 0
    for p in stat_logs:
        s = parse_stat_log(p)
        max_cliff_deferrals = max(max_cliff_deferrals, s["max_cliff_deferrals"])
        max_cliff_episodes = max(max_cliff_episodes, s["max_cliff_episodes"])
        max_preemptions = max(max_preemptions, s["max_preemptions"])
        max_queued_jobs = max(max_queued_jobs, s["max_queued_jobs"])

    return {
        "rows": rows,
        "preempt_tipping_rate": preempt_tipping,
        "max_cliff_deferrals": max_cliff_deferrals,
        "max_cliff_episodes": max_cliff_episodes,
        "max_preemptions_in_stat_log": max_preemptions,
        "max_queued_jobs_in_stat_log": max_queued_jobs,
        "stat_logs": [str(p) for p in stat_logs],
    }


def summarize_correctness(smoke_dir: Path) -> Dict[str, object]:
    summary_csv = smoke_dir / "inferloop_cloud_sweep_summary.csv"
    rows = read_csv(summary_csv)
    if not rows:
        return {"passed": False, "reason": "missing summary csv", "rows": []}

    ok = True
    reasons: List[str] = []
    for r in rows:
        total = to_int(r, "total", 0)
        succ = to_int(r, "ok", 0)
        preempt = to_int(r, "preempted", 0)
        kv_rej = to_int(r, "kv_overflow_reject", 0)
        dec_fail = to_int(r, "decode_fail", 0)
        if succ != total:
            ok = False
            reasons.append(f"rate={r.get('rate_rps')} ok({succ}) != total({total})")
        if preempt != 0 or kv_rej != 0 or dec_fail != 0:
            ok = False
            reasons.append(
                f"rate={r.get('rate_rps')} preempted={preempt} kv_reject={kv_rej} decode_fail={dec_fail}"
            )
    return {"passed": ok, "reason": "; ".join(reasons), "rows": rows}


def write_txt(path: Path, obj: Dict[str, object]) -> None:
    lines: List[str] = []
    lines.append("InferLoop short-cycle core evidence")
    lines.append("")
    lines.append("[1] Correctness")
    corr = obj["correctness"]
    lines.append(f"  passed: {corr.get('passed')}")
    if corr.get("reason"):
        lines.append(f"  reason: {corr.get('reason')}")
    lines.append("")

    lines.append("[2] vLLM tipping point")
    vllm = obj["vllm"]
    lines.append(f"  preempt_tipping_rate: {vllm.get('preempt_tipping_rate')}")
    lines.append(f"  failure_tipping_rate: {vllm.get('failure_tipping_rate')}")
    lines.append("")

    lines.append("[3] InferLoop cliff evidence")
    c_off = obj["inferloop_cliff_off"]
    c_on = obj["inferloop_cliff_on"]
    lines.append(f"  cliff_off preempt_tipping_rate: {c_off.get('preempt_tipping_rate')}")
    lines.append(f"  cliff_off max_preemptions_in_stat_log: {c_off.get('max_preemptions_in_stat_log')}")
    lines.append(f"  cliff_on max_cliff_deferrals: {c_on.get('max_cliff_deferrals')}")
    lines.append(f"  cliff_on max_cliff_episodes: {c_on.get('max_cliff_episodes')}")
    lines.append(f"  cliff_on max_queued_jobs_in_stat_log: {c_on.get('max_queued_jobs_in_stat_log')}")
    lines.append(f"  cliff_on max_preemptions_in_stat_log: {c_on.get('max_preemptions_in_stat_log')}")
    lines.append("")

    verdict = obj["verdict"]
    lines.append("[Verdict]")
    lines.append(f"  readiness_for_cloud_full_eval: {verdict.get('ready')}")
    lines.append(f"  notes: {verdict.get('notes')}")
    lines.append("")
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--base-dir", required=True, help="result/short_cycle_core_*")
    args = ap.parse_args()

    base = Path(args.base_dir).resolve()
    smoke_dir = base / "01_correctness_smoke"
    vllm_dir = base / "02_vllm_tipping"
    il_off_dir = base / "03_inferloop_cliff_compare" / "cliff_off"
    il_on_dir = base / "03_inferloop_cliff_compare" / "cliff_on"

    correctness = summarize_correctness(smoke_dir)
    vllm = summarize_vllm(vllm_dir / "vllm_sweep_summary.csv")
    cliff_off = summarize_inferloop_mode(il_off_dir)
    cliff_on = summarize_inferloop_mode(il_on_dir)

    ready = bool(
        correctness.get("passed")
        and vllm.get("preempt_tipping_rate") is not None
        and cliff_on.get("max_cliff_deferrals", 0) > 0
        and cliff_on.get("max_cliff_episodes", 0) > 0
    )
    notes = []
    if not correctness.get("passed"):
        notes.append("correctness smoke failed")
    if vllm.get("preempt_tipping_rate") is None:
        notes.append("vLLM tipping point not observed in this sweep")
    if cliff_on.get("max_cliff_deferrals", 0) <= 0:
        notes.append("InferLoop cliff deferral not observed")
    if cliff_on.get("max_cliff_episodes", 0) <= 0:
        notes.append("InferLoop cliff episodes not observed")

    out = {
        "base_dir": str(base),
        "correctness": correctness,
        "vllm": vllm,
        "inferloop_cliff_off": cliff_off,
        "inferloop_cliff_on": cliff_on,
        "verdict": {
            "ready": ready,
            "notes": "; ".join(notes) if notes else "all core evidence points observed",
        },
    }

    json_path = base / "core_evidence_summary.json"
    txt_path = base / "core_evidence_summary.txt"
    json_path.write_text(json.dumps(out, indent=2, ensure_ascii=True) + "\n", encoding="utf-8")
    write_txt(txt_path, out)

    print(f"[ok] wrote {json_path}")
    print(f"[ok] wrote {txt_path}")
    print(f"[verdict] ready={out['verdict']['ready']} notes={out['verdict']['notes']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

