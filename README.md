# Loom AI Materials

Materials reads a single authorized text or Markdown snapshot and returns its content and reference. Session owns the approved input. Harness checks the action and supplies the snapshot to this tool. Directory browsing and live file previews belong to [Files](https://github.com/03PIE-Eve/Loom-AI-Tool-Files).

## Distribution

Build against Workbench SDK 2.2.0 (contract 9), PluginRuntime 1.0.0 and LoomAiContracts 3.2.0 exactly. On Loom 2.2.9, update from 0.6.0 to 0.6.1 once the tool is idle. Upgrade to [Loom 2.2.5](https://github.com/03PIE-Eve/Loom/releases/tag/v2.2.5) before using this feature with Harness. If 0.5.0 is already loaded, restart Loom once to activate the update. Subsequent updates can switch in process when both packages qualify and the workbench confirms the affected instances are idle. Obtain a fresh tool description and approval after replacement. The tool never transfers snapshots or approval tickets. For Loom 2.1.0, keep 0.4.0 and its contract 8 peers. Its Qt plugin ID is `loom.ai.tool.materials`. Select MSVC x64 and Qt 5.15.2 and set `PLUGIN_RUNTIME_WORKBENCH_SDK`, `PLUGIN_RUNTIME_QT5152_ROOT` and `LOOM_AI_CONTRACTS` to the installation prefixes.

```powershell
cmake --preset msvc-release
cmake --build --preset msvc-release
ctest --preset msvc-release --no-tests=error
cmake --build --preset msvc-release --target loom_ai_tool_materials_package
```

See [Windows replacement verification](docs/design.md#复验) for the required host revision, the migration boundary and isolated fixtures.
