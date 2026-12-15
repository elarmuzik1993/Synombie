"""Prompt/request size for the scripted 'darker + wobble' turn (rough tokens = chars/4)."""
import json, os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from synthproto import tools as T, schema
from synthproto.agent import run_turn
from synthproto.providers import AnthropicAdapter, OpenAIAdapter
from tests.test_agent_providers_mcp import make_llm, darker_wobble_brain

s = T.Session()
sp = T.system_prompt(s)
tool_json = json.dumps([{"name": t.name, "description": t.description, "input_schema": t.input_schema} for t in T.TOOLS])
out = {"params": len(schema.PARAMS), "tools": len(T.TOOLS),
       "system_prompt_tokens": len(sp)//4, "tool_defs_tokens": len(tool_json)//4}
for name, ad, fmt in (("anthropic", AnthropicAdapter(), "anthropic"), ("openai", OpenAIAdapter(), "openai")):
    s = T.Session()
    r, _ = run_turn(s, ad, make_llm(fmt, darker_wobble_brain()), "Make it darker with a slow wobble")
    out[name] = {"steps": r.steps, "tool_calls": len(r.tool_log), "request_tokens_per_step": [b//4 for b in r.request_bytes],
                 "total_input_tokens": sum(r.request_bytes)//4, "diff": r.diff_summary}
os.makedirs("results", exist_ok=True)
json.dump(out, open("results/llm_metrics.json", "w"), indent=1)
print(json.dumps(out, indent=1))
