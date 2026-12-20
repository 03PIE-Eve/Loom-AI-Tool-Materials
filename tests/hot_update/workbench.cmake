# 通过 CMake 的项目钩子接入测试，避免工作台发行目标依赖 AI 契约。
include_guard(GLOBAL)
function(materials_add_probe)
    add_executable(materials_probe EXCLUDE_FROM_ALL
        "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/probe.cpp"
        "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/consumer.cpp"
        "${PROJECT_SOURCE_DIR}/app/plugin_workbench/brand.cpp")
    target_link_libraries(materials_probe PRIVATE plugin_runtime_external_workbench)
    target_include_directories(materials_probe PRIVATE "$ENV{LOOM_AI_CONTRACTS}/include")
    target_compile_definitions(materials_probe PRIVATE PLUGIN_RUNTIME_PRODUCT_VERSION="${PROJECT_VERSION}")
    plugin_runtime_target_defaults(materials_probe)
endfunction()
cmake_language(DEFER CALL materials_add_probe)
