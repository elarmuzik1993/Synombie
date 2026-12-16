"""Optional MCP server exposing the SAME tool registry, so Claude Desktop /
Claude Code / any MCP client can drive the synth. In the plugin this would
be a localhost Streamable HTTP endpoint (C++ SDK); here it is the Python
SDK's low-level Server, which takes raw JSON Schemas straight from the
registry (no per-tool code)."""
from __future__ import annotations

import json

import mcp_types as types
from mcp.server import Server

from . import tools as T


def build_server(session: T.Session) -> Server:
    async def list_tools(ctx, params):
        return types.ListToolsResult(tools=[
            types.Tool(name=t.name, description=t.description, input_schema=t.input_schema) for t in T.TOOLS])

    async def call_tool(ctx, params):
        # External clients edit in their own undo step, same as chat turns.
        session.patch.begin(f"MCP: {params.name}")
        res, err = T.call(session, params.name, params.arguments or {})
        session.patch.commit()
        return types.CallToolResult(content=[types.TextContent(type="text", text=json.dumps(res))], is_error=err)

    return Server("aisynth", on_list_tools=list_tools, on_call_tool=call_tool)
