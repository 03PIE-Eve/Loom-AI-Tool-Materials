# Loom AI Tool Materials

## 0.6.0

- 资料工具支持在空闲时切换到后续兼容版本。搭配 Harness 时，请先升级到 [Loom 2.2.5](https://github.com/03PIE-Eve/Loom/releases/tag/v2.2.5)。模型服务和其他插件仍按各自的换版方式处理。
- 若 0.5.0 已加载，首次升级到 0.6.0 后请重开工作台。管理器 2.2.0 可能在提交后才提示重开。
- 更新时等待读取完成。换版或失败恢复后，请重新获取资料工具说明并审批。旧代授权、快照和服务引用不会移交。
- 本包适用于 Windows x64，工作台契约 9。使用 Workbench SDK 2.2.0、PluginRuntime 1.0.0 和 AI Contracts 3.2.0 构建。

## 0.5.0

使用 Workbench SDK 2.2.0（契约 9）、PluginRuntime 1.0.0 和 AI Contracts 3.2.0 重新构建。快照仍由 Session 授权、Harness 分派。取消读取和摘要不符均不得交付内容。重挂后旧服务引用失效。

适用于 Windows x64 的 Loom 2.2.0。更新后重启工作台生效。契约 8 请保留 0.4.0。

## 0.4.0

使用 AI Contracts 3.1.0 独立构建。原材料快照和审批流程与平台能力隔离。

适用于 Windows x64 的 Loom 2.1.0 和工作台契约 8。更新后重启工作台生效。

## 0.3.0

提供按快照读取的资料工具。停用后旧代引用失效，重挂时需要重新授权。

适用于 Windows x64 的 Loom 2.1.0 和工作台契约 8。更新后重启工作台生效。
