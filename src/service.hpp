/** @file service.hpp
 * @brief 工厂与直接挂载测试使用同一份资料读取服务声明。
 */
#pragma once
#include <loom_ai/ports.hpp>

/** @brief 根实例持有唯一读取端口，退役后由内核撤销发布。 */
inline std::vector<plugin_runtime::ServiceOutput> materialOutputs()
{
    using namespace loom_ai::ports;
    return {plugin_runtime::ServiceOutput::of<MaterialToolPort>({materialsKey})};
}

/** @brief 每次激活生成新的资料工具代号，不继承旧代授权或快照。 */
plugin_runtime::Task<void> activateMaterials(plugin_runtime::Context context);
