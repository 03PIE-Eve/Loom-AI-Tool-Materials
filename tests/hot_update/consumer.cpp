/** @file consumer.cpp
 * @brief 校验受管理的直接订阅及正式 Harness 的工具代号、一次授权、回执和读取结果。
 */
#include "consumer.hpp"
#include <loom_ai/action_receipts.hpp>
#include <loom_ai/material_source.hpp>
#include <QCryptographicHash>

namespace pilot {
namespace {
const ServiceKey subscriptionKey{"test.materials.subscription"};

/** @brief 资料内容仅驻留内存。发往 Harness 的元数据不含正文。 */
ai::Material sample()
{
    const QByteArray bytes("controlled material");
    return {"m1", "sample.md", bytes, QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex()};
}
} // namespace

/** @brief 一次只处理一个审批请求。计数用于发现重复分派。 */
struct Owner final : ai::MaterialSourcePort {
    QString pending;
    QString grant;
    int prepared = 0;
    int checkouts = 0;
    int revoked = 0;

    /** @brief 绑定运行、动作和摘要，拒绝提前传入正文。 */
    Result<QString> prepare(const QString& run, const QString& id, const ai::Material& meta) override
    {
        ++prepared;
        if (run != "pilot" || id.isEmpty() || !pending.isEmpty() || !meta.bytes.isEmpty() ||
            meta.id != sample().id || meta.name != sample().name || meta.sha256 != sample().sha256)
            return Result<QString>::failure(makeError(ErrorCode::InvalidArgument, "unexpected pilot snapshot"));
        pending = id;
        return Result<QString>::success(id + "-ticket");
    }

    /** @brief 取回前核销已确认的票据，禁止二次读取。 */
    Result<ai::Material> checkout(const QString& run, const QString& id, const QString& ticket) override
    {
        ++checkouts;
        if (run != "pilot" || id.isEmpty() || id != pending || grant != id || ticket != id + "-ticket")
            return Result<ai::Material>::failure(makeError(ErrorCode::InvalidArgument, "pilot read was not approved"));
        pending.clear();
        grant.clear();
        return Result<ai::Material>::success(sample());
    }

    /** @brief 撤销未消费的对应票据。 */
    void discard(const QString& run, const QString& id, const QString& ticket) override
    {
        if (run == "pilot" && pending == id && ticket == id + "-ticket") {
            ++revoked;
            pending.clear();
            grant.clear();
        }
    }
};

std::shared_ptr<Owner> mountOwner(Kernel& kernel)
{
    auto source = std::make_shared<Owner>();
    const auto runtime = kernel.registerPlugin("test.materials.owner", [source](Context context) {
        const auto result = context.provide<ai::MaterialSourcePort>({ai::materialSourceKey}, source);
        return result.hasValue() ? completedTask() : failedTask(result.error());
    }, {}, {ServiceOutput::of<ai::MaterialSourcePort>({ai::materialSourceKey})}).value();
    completed(kernel.mount(runtime).value().whenActiveAfter());
    return source;
}

void mountSubscription(Kernel& kernel)
{
    const auto runtime = kernel.registerPlugin("test.materials.consumer", [](Context context) {
        const auto ref = context.consume<ai::MaterialToolPort>({ai::materialsKey});
        if (!ref.hasValue()) return failedTask(ref.error());
        auto subscription = std::make_shared<Subscription>(Subscription{ref.value(), readerId(ref.value())});
        const auto result = context.provide(subscriptionKey, std::move(subscription));
        return result.hasValue() ? completedTask() : failedTask(result.error());
    }, {ServiceRequirement::of<ai::MaterialToolPort>({ai::materialsKey})}, {ServiceOutput::of<Subscription>(subscriptionKey)}).value();
    completed(kernel.mount(runtime).value().whenActiveAfter());
}

namespace {
/** @brief 两条读取路径都必须精确返回同一份资料和唯一引用。 */
void verify(const ai::ToolReply& reply)
{
    CHECK(reply.text == QString::fromUtf8(sample().bytes));
    CHECK(reply.references.size() == 1 && reply.references.front() == sample().id);
}

/** @brief 旧代动作使用全新的动作号，以便区分代号失效和日志去重。 */
QString runHarness(Kernel& kernel, Owner& owner, const QString& action, const QString& reader, const Reading* stale)
{
    const auto harness = kernel.services().find<ai::HarnessPort>({ai::harnessKey}).value();
    const auto receipts = kernel.services().find<ai::ActionReceiptPort>({ai::actionReceiptsKey}).value();
    QString generation;
    CHECK(harness.withService([&](ai::HarnessPort& port) {
        for (const auto& tool : port.tools()) {
            if (tool.name != "read_material") continue;
            CHECK(generation.isEmpty());
            generation = tool.generation;
        }
    }).hasValue());
    CHECK(generation.endsWith("/" + reader));
    auto metadata = sample();
    metadata.bytes.clear();
    CancellationSource caller;
    const ai::RunInput input{"pilot", "read", {metadata.id}, {metadata}, caller.token()};
    auto reply = std::make_shared<ai::ToolReply>();
    QVector<ai::PublicUpdate> events;
    const auto submit = [&](const QString& id, const QString& tool) {
        return harness.invoke([&](ai::HarnessPort& port) {
            ai::ToolAction request{input.runId, id, "read_material", tool, {{"materialId", metadata.id}}};
            return port.execute(input, request, [&](const ai::PublicUpdate& event) { events.append(event); }, reply);
        });
    };
    const auto before = owner.checkouts;
    const auto prepared = owner.prepared;
    CHECK(prepared == before + owner.revoked);
    if (stale) {
        CHECK(stale->harnessGeneration != generation);
        const auto denied = settled(submit(action + "-stale", stale->harnessGeneration));
        CHECK(!denied->hasValue() && denied->error().code == ErrorCode::ServiceRetiring);
        CHECK(owner.prepared == prepared && owner.checkouts == before && events.isEmpty() && reply->text.isEmpty());
    }
    const auto pending = submit(action, generation);
    CHECK(!pending.isReady() && !events.isEmpty() && events.back().kind == "approval_requested");
    CHECK(owner.pending == action && owner.prepared == prepared + 1 && owner.checkouts == before);
    owner.grant = action;
    bool accepted = false;
    CHECK(harness.withService([&](ai::HarnessPort& port) { accepted = port.answer(input.runId, action, true); }).hasValue());
    CHECK(accepted);
    completed(pending);
    verify(*reply);
    CHECK(owner.checkouts == before + 1 && owner.pending.isEmpty() && owner.grant.isEmpty());
    ai::ActionReceipt receipt;
    CHECK(receipts.withService([&](ai::ActionReceiptPort& port) { receipt = port.lookup(input.runId, action); }).hasValue());
    CHECK(receipt.status == ai::ActionReceiptStatus::Completed && receipt.harnessApproved && receipt.ownerCheckout);
    CHECK(receipt.generation == generation && receipt.references.size() == 1);
    CHECK(receipt.references.front() == reply->references.front());
    CHECK(!settled(submit(action, generation))->hasValue() && owner.prepared == prepared + 1 && owner.checkouts == before + 1);
    std::cout << "MAT harness=" << generation.toStdString() << " checkout=" << owner.checkouts
              << " staleRejected=" << (stale != nullptr) << " replayRejected=1" << std::endl;
    return generation;
}
} // namespace

std::function<void()> awaitRevocation(Kernel& kernel, const std::shared_ptr<Owner>& owner,
                                      const QString& action, const Reading& current)
{
    if (!owner) return [] {};
    const auto harness = kernel.services().find<ai::HarnessPort>({ai::harnessKey}).value();
    const auto receipts = kernel.services().find<ai::ActionReceiptPort>({ai::actionReceiptsKey}).value();
    const auto checkouts = owner->checkouts;
    const auto revoked = owner->revoked;
    auto metadata = sample();
    metadata.bytes.clear();
    auto reply = std::make_shared<ai::ToolReply>();
    const auto pending = harness.invoke([&](ai::HarnessPort& port) {
        const ai::RunInput input{"pilot", "read", {metadata.id}, {metadata}, {}};
        ai::ToolAction request{"pilot", action, "read_material", current.harnessGeneration, {{"materialId", metadata.id}}};
        return port.execute(input, request, [](const ai::PublicUpdate&) {}, reply);
    });
    CHECK(!pending.isReady() && owner->pending == action && owner->checkouts == checkouts);
    // 资料所有者已经允许，Harness 尚未确认。换版后必须撤销未核销的旧授权。
    owner->grant = action;
    return [=] {
        const auto result = settled(pending);
        CHECK(!result->hasValue() && result->error().code == ErrorCode::OperationCancelled);
        CHECK(owner->pending.isEmpty() && owner->grant.isEmpty() && owner->revoked == revoked + 1);
        CHECK(owner->checkouts == checkouts && reply->text.isEmpty() && reply->references.isEmpty());
        bool accepted = true;
        CHECK(harness.withService([&](ai::HarnessPort& port) { accepted = port.answer("pilot", action, true); }).hasValue());
        CHECK(!accepted);
        ai::ActionReceipt receipt;
        CHECK(receipts.withService([&](ai::ActionReceiptPort& port) { receipt = port.lookup("pilot", action); }).hasValue());
        CHECK(receipt.status == ai::ActionReceiptStatus::Cancelled && !receipt.harnessApproved && !receipt.ownerCheckout);
        std::cout << "MAT pending=" << action.toStdString() << " revoked=1 staleApprovalRejected=1" << std::endl;
    };
}

Reading read(Kernel& kernel, Owner* owner, const QString& action, const Reading* stale)
{
    if (stale) CHECK(!stale->subscription.withService([](Subscription&) {}).hasValue());
    const auto subscription = kernel.services().find<Subscription>(subscriptionKey).value();
    const auto current = kernel.services().find<ai::MaterialToolPort>({ai::materialsKey}).value();
    const auto generation = readerId(current);
    CHECK(!stale || generation != stale->generation);
    auto reply = std::make_shared<ai::ToolReply>();
    completed(subscription.invoke([&](Subscription& listener) {
        CHECK(listener.generation == generation);
        return listener.reader.invoke([&](ai::MaterialToolPort& service) {
            return service.read(sample(), {}, reply);
        });
    }));
    verify(*reply);
    std::cout << "MAT read=" << action.toStdString() << " service=" << generation.toStdString()
              << " previousRetired=" << (stale != nullptr) << " content=ok" << std::endl;
    return {subscription, generation, owner ? runHarness(kernel, *owner, action, generation, stale) : QString{}};
}
} // namespace pilot
