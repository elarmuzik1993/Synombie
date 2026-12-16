"""Provider adapters. Two wire formats cover the field:

* "anthropic"  - Anthropic Messages API (tool_use / tool_result blocks)
* "openai"     - OpenAI Chat Completions format, also spoken by Gemini's
                 OpenAI-compatibility endpoint, OpenRouter, Groq, Ollama,
                 LM Studio and most local servers.

The agent loop speaks a neutral message list; adapters translate both ways.
Network I/O is NOT here: the plugin's HTTP client sends build_request()'s
body and hands the JSON back to parse_response(), so adapters are pure and
unit-testable.
"""
from __future__ import annotations

import copy
import json
import re
import uuid
from dataclasses import dataclass, field
from typing import Any


@dataclass
class ToolCall:
    id: str
    name: str
    args: Any  # dict, or raw string if the model sent malformed JSON


@dataclass
class AssistantTurn:
    text: str = ""
    tool_calls: list[ToolCall] = field(default_factory=list)
    stop: str = ""


# ---- endpoint presets the user picks from (base URLs are editable in the UI)
PRESETS = {
    "Anthropic": {"format": "anthropic", "base_url": "https://api.anthropic.com/v1/messages"},
    "OpenAI": {"format": "openai", "base_url": "https://api.openai.com/v1/chat/completions"},
    "Gemini (OpenAI-compatible)": {"format": "openai", "base_url": "https://generativelanguage.googleapis.com/v1beta/openai/chat/completions"},
    "OpenRouter": {"format": "openai", "base_url": "https://openrouter.ai/api/v1/chat/completions"},
    "Ollama (local)": {"format": "openai", "base_url": "http://localhost:11434/v1/chat/completions"},
    "LM Studio (local)": {"format": "openai", "base_url": "http://localhost:1234/v1/chat/completions"},
}


def portable_schema(s: Any, level: str = "full") -> Any:
    """'basic' = lowest common denominator JSON Schema: no anyOf/oneOf/type
    arrays (turned into string + description). The tool layer coerces
    strings back to numbers/bools, so nothing is lost."""
    if level == "full":
        return s
    s = copy.deepcopy(s)

    def walk(node):
        if isinstance(node, dict):
            for key in ("anyOf", "oneOf"):
                if key in node:
                    desc = node.get("description", "")
                    node.clear()
                    node.update({"type": "string", "description": (desc + " (send numbers as text, e.g. \"1200\")").strip()})
                    return node
            if isinstance(node.get("type"), list):
                node["type"] = "string"
            for k in ("$schema", "additionalProperties", "default"):
                node.pop(k, None)
            for v in node.values():
                walk(v)
        elif isinstance(node, list):
            for v in node:
                walk(v)
        return node

    return walk(s)


class AnthropicAdapter:
    fmt = "anthropic"

    def __init__(self, model="claude-sonnet-5-5", max_tokens=2048, schema_level="full"):
        self.model, self.max_tokens, self.schema_level = model, max_tokens, schema_level

    def build_request(self, system: str, messages: list[dict], tools) -> dict:
        out = []
        for m in messages:
            if m["role"] == "user":
                out.append({"role": "user", "content": m["text"]})
            elif m["role"] == "assistant":
                blocks = []
                if m.get("text"):
                    blocks.append({"type": "text", "text": m["text"]})
                for c in m.get("tool_calls", []):
                    blocks.append({"type": "tool_use", "id": c.id, "name": c.name,
                                   "input": c.args if isinstance(c.args, dict) else {}})
                out.append({"role": "assistant", "content": blocks})
            elif m["role"] == "tool_results":
                out.append({"role": "user", "content": [
                    {"type": "tool_result", "tool_use_id": r["id"], "content": r["content"], "is_error": r["is_error"]}
                    for r in m["results"]]})
        return {
            "model": self.model, "max_tokens": self.max_tokens, "system": system,
            "tools": [{"name": t.name, "description": t.description,
                       "input_schema": portable_schema(t.input_schema, self.schema_level)} for t in tools],
            "messages": out,
        }

    def parse_response(self, raw: dict) -> AssistantTurn:
        if raw.get("type") == "error":
            raise RuntimeError(raw.get("error", {}).get("message", "provider error"))
        t = AssistantTurn(stop=raw.get("stop_reason", ""))
        for b in raw.get("content", []):
            if b.get("type") == "text":
                t.text += b.get("text", "")
            elif b.get("type") == "tool_use":
                t.tool_calls.append(ToolCall(b["id"], b["name"], b.get("input", {})))
        return t


_FENCE = re.compile(r"```(?:json)?\s*(\{.*?\})\s*```", re.S)


class OpenAIAdapter:
    fmt = "openai"

    def __init__(self, model="gpt-5", schema_level="full", text_tool_fallback=True):
        self.model, self.schema_level, self.text_tool_fallback = model, schema_level, text_tool_fallback

    def build_request(self, system: str, messages: list[dict], tools) -> dict:
        out = [{"role": "system", "content": system}]
        for m in messages:
            if m["role"] == "user":
                out.append({"role": "user", "content": m["text"]})
            elif m["role"] == "assistant":
                msg = {"role": "assistant", "content": m.get("text") or None}
                if m.get("tool_calls"):
                    msg["tool_calls"] = [{"id": c.id, "type": "function", "function": {
                        "name": c.name,
                        "arguments": c.args if isinstance(c.args, str) else json.dumps(c.args)}}
                        for c in m["tool_calls"]]
                out.append(msg)
            elif m["role"] == "tool_results":
                for r in m["results"]:
                    content = r["content"] if not r["is_error"] else "ERROR: " + r["content"]
                    out.append({"role": "tool", "tool_call_id": r["id"], "content": content})
        return {
            "model": self.model, "messages": out, "tool_choice": "auto",
            "tools": [{"type": "function", "function": {
                "name": t.name, "description": t.description,
                "parameters": portable_schema(t.input_schema, self.schema_level)}} for t in tools],
        }

    def parse_response(self, raw: dict) -> AssistantTurn:
        if "error" in raw:
            err = raw["error"]
            raise RuntimeError(err.get("message", str(err)) if isinstance(err, dict) else str(err))
        ch = raw["choices"][0]
        msg = ch.get("message", {})
        t = AssistantTurn(text=msg.get("content") or "", stop=ch.get("finish_reason", ""))
        for c in msg.get("tool_calls") or []:
            fn = c.get("function", {})
            args = fn.get("arguments", "{}")
            if isinstance(args, str):
                try:
                    args = json.loads(args) if args.strip() else {}
                except json.JSONDecodeError:
                    pass  # keep raw string; tool layer reports it to the model
            t.tool_calls.append(ToolCall(c.get("id") or f"call_{uuid.uuid4().hex[:8]}", fn.get("name", ""), args))
        # Small local models sometimes print the call as JSON text instead.
        if not t.tool_calls and self.text_tool_fallback and t.text:
            for m in _FENCE.finditer(t.text):
                try:
                    obj = json.loads(m.group(1))
                except json.JSONDecodeError:
                    continue
                if isinstance(obj, dict) and "name" in obj and ("arguments" in obj or "parameters" in obj):
                    t.tool_calls.append(ToolCall(f"call_{uuid.uuid4().hex[:8]}", obj["name"],
                                                 obj.get("arguments", obj.get("parameters", {}))))
            if t.tool_calls:
                t.text = _FENCE.sub("", t.text).strip()
        return t


def make_adapter(fmt: str, **kw):
    return {"anthropic": AnthropicAdapter, "openai": OpenAIAdapter}[fmt](**kw)
