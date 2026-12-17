# Loom AI Materials

Materials reads a single authorized text or Markdown snapshot and returns its content and reference. Session owns the approved input. Harness checks the action and supplies the snapshot to this tool. Directory browsing and live file previews belong to [Files](https://github.com/03PIE-Eve/Loom-AI-Tool-Files).

## Distribution

Build against Workbench SDK 2.1.0 (contract 8), PluginRuntime 0.5.0 and LoomAiContracts 3.0.0 exactly. Restart the workbench to activate an update. Its Qt plugin ID is `loom.ai.tool.materials`. Select MSVC x64 and Qt 5.15.2 and set `PLUGIN_RUNTIME_WORKBENCH_SDK`, `PLUGIN_RUNTIME_QT5152_ROOT` and `LOOM_AI_CONTRACTS` to the installation prefixes.

```powershell
cmake --preset msvc-release
cmake --build --preset msvc-release
ctest --preset msvc-release
cmake --build --preset msvc-release --target loom_ai_tool_materials_package
```
