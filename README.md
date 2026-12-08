# Loom AI Materials

Accept an authorized immutable text or Markdown snapshot and return its content and reference.

## Distribution

This service builds against the installed PluginRuntime SDK and the separately installed LoomAiContracts 1.x CMake package. Its Qt plugin ID is `loom.ai.tool.materials`. Select the matching x64 MSVC toolchain and set `PLUGIN_RUNTIME_WORKBENCH_SDK`, `PLUGIN_RUNTIME_QT5152_ROOT` and `LOOM_AI_CONTRACTS` to the installation prefixes.

```powershell
cmake --preset msvc-release
cmake --build --preset msvc-release
ctest --preset msvc-release
cmake --build --preset msvc-release --target loom_ai_tool_materials_package
```
