# 正常换版直接加载发行候选。隔离故障包复用正式工厂，只替换业务激活。
plugin_runtime_add_qt_plugin(materials_failed
    SOURCE "${PROJECT_SOURCE_DIR}/src/plugin.cpp"
    MODULE_ID org.loom.ai.tool.materials PLUGIN_ID loom.ai.tool.materials
    MODULE_VERSION "0.6.2")
set_target_properties(materials_failed PROPERTIES
    ARCHIVE_OUTPUT_NAME materials_failed
    OUTPUT_NAME loom_ai_tool_materials)
target_sources(materials_failed PRIVATE failure.cpp)
target_include_directories(materials_failed PRIVATE "${PROJECT_SOURCE_DIR}/src")
target_link_libraries(materials_failed PRIVATE LoomAi::Contracts)
plugin_runtime_add_extension_package(materials_failed
    PACKAGE_JSON "${PROJECT_SOURCE_DIR}/package.json"
    README "${PROJECT_SOURCE_DIR}/README.md" CHANGELOG "${PROJECT_SOURCE_DIR}/CHANGELOG.md")
