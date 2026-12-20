/** @file service.cpp
 * @brief 只读取所有者批准的不可变快照，服务在一次实例激活期间有效。
 */
#include "service.hpp"
#include <QCryptographicHash>
#include <QTextCodec>
#include <QUuid>

using namespace plugin_runtime;
using namespace loom_ai::ports;

namespace {
/** @brief 工具代号随实例重新生成，兑换授权和资料存储由调用方管理。 */
class MaterialReader final : public MaterialToolPort {
public:
    /** @brief 向消费者返回本代工具说明。 */
    ToolDescription describe() const override
    {
        const QJsonObject fields{{"materialId", QJsonObject{{"type", "string"}}}};
        const QJsonObject schema{{"type", "object"}, {"properties", fields},
            {"required", QJsonArray{"materialId"}}, {"additionalProperties", false}};
        return {QStringLiteral("read_material"), generation_,
            {{"name", "read_material"}, {"description", "Read a selected text snapshot by materialId."},
             {"parameters", schema}}};
    }

    /** @brief 在写入回复前验证取消、资料身份、内容摘要与文本编码。 */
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

std::vector<ServiceOutput> materialOutputs()
{
    return {ServiceOutput::of<MaterialToolPort>({materialsKey})};
}

plugin_runtime::Task<void> activateMaterials(Context context)
{
    auto published = context.provide<MaterialToolPort>({materialsKey}, std::make_shared<MaterialReader>());
    return published.hasValue() ? completedTask() : failedTask(published.error());
}
