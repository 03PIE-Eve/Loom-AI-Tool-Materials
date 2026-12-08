#include "service.hpp"
#include <plugin_runtime/module/qt_plugin.hpp>

class MaterialsInstance final : public QObject, public plugin_runtime::module::IQtInstanceV1 {
    Q_OBJECT
    Q_INTERFACES(plugin_runtime::module::IQtInstanceV1)
public:
    plugin_runtime::Task<void> activate(plugin_runtime::Context context) override
    {
        return activateMaterials(std::move(context));
    }
};

class MaterialsFactory final : public QObject, public plugin_runtime::module::IQtPluginV1 {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.pluginruntime.IQtPluginV1/1.0" FILE "plugin_runtime_plugin_metadata.json")
    Q_INTERFACES(plugin_runtime::module::IQtPluginV1)
public:
    QStringList pluginIds() const override { return {QStringLiteral(PLUGIN_RUNTIME_QT_UI_PLUGIN_ID)}; }
    QObject* create(const QString& id) override
    {
        return id == QStringLiteral(PLUGIN_RUNTIME_QT_UI_PLUGIN_ID) ? new MaterialsInstance : nullptr;
    }
};
#include "plugin.moc"
