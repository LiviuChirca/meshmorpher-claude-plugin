---
name: meshmorpher
description: Work with the running Mesh Morpher app through its MCP tools - inspect graphs, sculpt, paint, rig, run Python in the app and read the docs. Use when the user asks about a Mesh Morpher graph, mesh, rig or tool.
---

# Working with Mesh Morpher

Mesh Morpher is a node-graph application for mesh editing, sculpting, rigging and morph-target authoring. Data flows
through nodes (Load Mesh -> Sculpt Mesh -> Export). The selected node owns the interactive tool and the viewport
preview. A tool session edits the preview only: accept_tool commits it to the node's output and cancel_tool discards it.

## Connection

- The tools come from the Mesh Morpher app running on this computer. If none are listed, call meshmorpher_status.
- meshmorpher_launch starts the app. Call it only when the user asks for the app to be started.
- With several copies running, meshmorpher_instances lists them and meshmorpher_use_instance picks one.
- Once connected, read the resource meshmorpher://app/instructions. It holds the app's own working rules and is
  always newer than this text.

## Units and conventions

- Lengths are centimetres. Axes are Unreal's: X forward, Y right, Z up.
- Image coordinates are normalized 0..1 (x right, y down) and refer to the capture_id of the image they were read from.
  Look again after any camera change.

## Working method

1. Orient first: get_app_state, then get_graph. The user may have changed things since the last turn.
2. Inspect before assuming: mesh_stats, measure and probe_surface for geometry, search_docs for a node or setting
   you have not used.
3. Act in small batches. Edits that change the preview return a mesh_delta; an unchanged or tiny delta means the
   edit missed.
4. Verify with numbers first (mesh_delta, assert_state, verify_export), then with look, only when shape or
   appearance matters. Images are expensive.
5. Undo is free. Call checkpoint before a large experiment. Do not save over the user's file or overwrite an export
   unless asked.

## Tools

- Sculpting, painting and posing use the typed tools: list_tools and get_tool_properties say what each is for, then
  activate_tool, stroke and the rest.
- execute_python with mm.app suits loops, analysis and bulk edits. Running code needs the user's approval in the app,
  given once per session.
- The tool list may be a small core set. search_tools finds the rest and load_toolset adds them.
- search_docs and get_docs cover nodes, tools, settings and the Python API.
