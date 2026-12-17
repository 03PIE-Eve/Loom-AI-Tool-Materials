# Loom AI Materials

Materials reads a single authorized text or Markdown snapshot and returns its content and reference. Session owns the approved input. Harness checks the action and supplies the snapshot to this tool. Directory browsing and live file previews belong to [Files](https://github.com/03PIE-Eve/Loom-AI-Tool-Files).

## Distribution

This revision targets Loom 1.1.0 (Workbench contract 7). The [build](CMakeLists.txt) requires PluginRuntime 0.4.0 exactly and a compatible LoomAiContracts 2.x package starting at 2.0. Use 2.10.0 for the released eight-plugin combination. Loom 2.0 requires a new contract 8 build and separate validation. Its Qt plugin ID is `loom.ai.tool.materials`. Select MSVC x64 and Qt 5.15.2 and set `PLUGIN_RUNTIME_WORKBENCH_SDK`, `PLUGIN_RUNTIME_QT5152_ROOT` and `LOOM_AI_CONTRACTS` to the installation prefixes.

```powershell
cmake --preset msvc-release
cmake --build --preset msvc-release
ctest --preset msvc-release
cmake --build --preset msvc-release --target loom_ai_tool_materials_package
```
