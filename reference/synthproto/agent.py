"""Agent loop: user text -> (LLM <-> tools)* -> pending diff the user
accepts or rejects. Runs on a background thread in the plugin; it never
touches the audio thread directly (edits go through the Patch, which the
plugin publishes to the engine via the lock-free handoff tested in rt/).
"""
from __future__ import annotations

import json
import time
from dataclasses import dataclass, field
from typing import Callable

from . import tools as T
from .patch import describe_diff, diff
from .providers import AssistantTurn


@dataclass
class TurnResult:
    text: str
    pending_diff: list[dict]
    steps: int
    tool_log: list[dict] = field(default_factory=list)
    stopped: str = "done"
    request_bytes: list[int] = field(default_factory=list)

    @property
    def diff_summary(self) -> str:
        return describe_diff(self.pending_diff)


def run_turn(session: T.Session, adapter, llm: Callable[[dict], dict], user_text: str,
             history: list[dict] | None = None, max_steps: int = 8, max_tool_calls: int = 24,
             deadline_s: float = 120.0) -> tuple[TurnResult, list[dict]]:
    """Returns (result, updated history). The patch transaction stays OPEN
    until the UI calls session.patch.commit() (Accept) or .reject()."""
    patch = session.patch
    patch.begin(user_text[:48])
    msgs = list(history or []) + [{"role": "user", "text": user_text}]
    log, req_sizes, calls, text = [], [], 0, ""
    t0 = time.monotonic()
    stopped = "max_steps"
    for step in range(1, max_steps + 1):
        req = adapter.build_request(T.system_prompt(session), msgs, T.TOOLS)
        req_sizes.append(len(json.dumps(req)))
        turn: AssistantTurn = adapter.parse_response(llm(req))
        msgs.append({"role": "assistant", "text": turn.text, "tool_calls": turn.tool_calls})
        text = turn.text or text
        if not turn.tool_calls:
            stopped = "done"
            break
        results = []
        for c in turn.tool_calls:
            calls += 1
            if calls > max_tool_calls:
                res, err = {"error": "Tool call budget for this request is used up. Summarise and stop."}, True
            else:
                res, err = T.call(session, c.name, c.args)
            log.append({"step": step, "tool": c.name, "args": c.args, "error": err, "result": res})
            results.append({"id": c.id, "name": c.name, "content": json.dumps(res), "is_error": err})
        msgs.append({"role": "tool_results", "results": results})
        if time.monotonic() - t0 > deadline_s:
            stopped = "deadline"
            break
    before = patch._txn[1] if patch._txn else patch.state
    return TurnResult(text, diff(before, patch.state), step, log, stopped, req_sizes), msgs
