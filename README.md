# Mesh Morpher for Claude, ChatGPT and Codex

This plugin connects Claude, ChatGPT and Codex to Mesh Morpher, a Windows desktop application for mesh editing,
sculpting, rigging and morph-target authoring. Once the plugin is enabled, the assistant can inspect and edit the
graph open in the running app, drive its sculpt and paint tools, run Python inside the app with your approval, and
search the Mesh Morpher documentation.

The plugin is a thin connector. All of the work happens in the Mesh Morpher app on your machine, and the app
requires a Mesh Morpher licence. The plugin works on Windows only: the bridge it starts is a Windows executable,
so on other systems the server fails to start.

## Using it

1. Install and start Mesh Morpher and activate your licence.
2. Install the plugin. In Claude Code:

   ```
   /plugin marketplace add LiviuChirca/meshmorpher-claude-plugin
   /plugin install meshmorpher@meshmorpher
   ```

   In Cowork, enable it in a session that runs on your computer.

   In Claude Desktop, download the `.mcpb` file from the
   [latest release](https://github.com/LiviuChirca/meshmorpher-claude-plugin/releases/latest) and double-click it, or drag it onto
   Settings > Extensions.
3. Ask Claude to work with your mesh. The bridge tools `meshmorpher_status` and `meshmorpher_instances` show what
   is connected. `meshmorpher_launch` starts the installed app, and only when Claude calls it at your request.

If you run several copies of Mesh Morpher, set the optional `instance` setting to the name of the one to use, for
example `Mesh Morpher 2`. Left empty, the plugin uses the first running copy.

Claude Code can also add the bridge directly without this plugin:

```
claude mcp add --scope user meshmorpher -- "<path to MeshMorpherMCP.exe>"
```

## ChatGPT and Codex

The same folder is also a plugin for the ChatGPT desktop app and Codex.

1. Add this repository as a marketplace: `codex plugin marketplace add LiviuChirca/meshmorpher-claude-plugin`
2. Install "Mesh Morpher" from the Plugins tab in the ChatGPT desktop app on Windows, or with `/plugins` in the
   Codex CLI.

It works in local threads only. ChatGPT on the web and on mobile cannot reach the app on your computer.

For the Codex IDE extension, add the bridge to `~/.codex/config.toml`:

```
[mcp_servers.meshmorpher]
command = '<path to MeshMorpherMCP.exe>'
```

## What this plugin runs, reads and sends

- **What it runs:** it starts `server/MeshMorpherMCP.exe`, a stdio MCP bridge. Its source is in `src/` and is
  built with CMake; the executable in `server/` is built from that source and signed.
- **What it reads:** `%LOCALAPPDATA%\MeshMorpher\instances\*.json` and `%LOCALAPPDATA%\MeshMorpher\mcp-endpoint.json`,
  which the running app writes. They hold the app's local URL and the bearer token the app requires. The bridge
  reads that token to authenticate to the app on the same machine and sends it nowhere else. It also reads the
  app's install location from `app-location.json` in the same folder and from the Windows registry.
- **What it connects to:** only `http://127.0.0.1:<port>/mcp` of a running Mesh Morpher on your own computer.
  The bridge makes no internet connections.
- **What it starts:** `meshmorpher_launch` starts the installed Mesh Morpher application, and only when the tool
  is called.
- **Licence:** the Mesh Morpher application requires a licence. Without one the app does not serve tools.
- **The app itself:** through the tools it exposes, Claude can ask the app to run Python code, which the app only
  does after you approve it. The app can reach AI providers only through the settings you configure in the app.
  This is disclosed because the plugin exposes those tools.

## Support and policies

- Documentation: https://docs.meshmorpher.com
- Support: https://meshmorpher.com/#contact
- Privacy policy: https://meshmorpher.com/page/privacy
- Source: https://github.com/LiviuChirca/meshmorpher-claude-plugin

## Licence

The bridge source, the skill text and the manifests in this repository are released under the MIT licence; see
`LICENSE`. The Mesh Morpher application is a separate product under its own licence terms and is not part of this
repository.
