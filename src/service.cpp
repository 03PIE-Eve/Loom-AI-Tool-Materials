#include "service.hpp"
#include <QCryptographicHash>
#include <QTextCodec>
#include <QUuid>

using namespace plugin_runtime;
using namespace loom_ai::ports;

namespace {
class MaterialReader final : public MaterialToolPort {
public:
    ToolDescription describe() const override
    {
        const QJsonObject fields{{"materialId", QJsonObject{{"type", "string"}}}};
        const QJsonObject schema{{"type", "object"}, {"properties", fields},
            {"required", QJsonArray{"materialId"}}, {"additionalProperties", false}};
        return {QStringLiteral("read_material"), generation_,
            {{"name", "read_material"}, {"description", "Read a selected text snapshot by materialId."},
             {"parameters", schema}}};
    }

    plugin_runtime::Task<void> read(Material snapshot, CancellationToken stop, std::shared_ptr<ToolReply> reply) override
    {
        if (stop.isCancellationRequested())
            return failedTask(makeError(ErrorCode::OperationCancelled, "material read cancelled"));
        if (!reply || snapshot.id.isEmpty() ||
            QCryptographicHash::hash(snapshot.bytes, QCryptographicHash::Sha256).toHex() != snapshot.sha256)
            return failedTask(makeError(ErrorCode::InvalidArgument, "invalid material snapshot"));
        QTextCodec::ConverterState state;
        const auto text = QTextCodec::codecForName("UTF-8")->toUnicode(snapshot.bytes.constData(), snapshot.bytes.size(), &state);
        if (state.invalidChars || state.remainingChars || text.contains(QChar::Null))
            return failedTask(makeError(ErrorCode::InvalidArgument, "material is not UTF-8 text"));
        reply->text = text;
        reply->references = QStringList{snapshot.id};
        return completedTask();
    }

private:
    const QString generation_ = QUuid::createUuid().toString(QUuid::WithoutBraces);
};
}

plugin_runtime::Task<void> activateMaterials(Context root)
{
    Runtime publisher([](Context ctx) {
        auto published = ctx.provide<MaterialToolPort>({materialsKey}, std::make_shared<MaterialReader>());
        return published.hasValue() ? completedTask() : failedTask(published.error());
    }, {}, {ServiceOutput::of<MaterialToolPort>({materialsKey})});
    auto child = root.inject(publisher);
    return child.hasValue() ? completedTask() : failedTask(child.error());
}
