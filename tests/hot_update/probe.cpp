/** @file probe.cpp
 * @brief 从真实工作台控制面验收 Windows DLL、服务与工作区的同进程换代和失败回退。
 */
#include "brand.hpp"
#include "workbench.hpp"
#include "workspace_extension_contract.hpp"
#include "consumer.hpp"
#include <plugin_runtime/loader/qt_file.hpp>
#include <plugin_runtime/module/manager.hpp>
#include <plugin_runtime/ui/extensions.hpp>
#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>
#include <algorithm>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace pilot {
using namespace plugin_runtime::workbench;
namespace {
/** @brief 与安装目录分开记录当前代和实例，允许首次升级时两者不同。 */
struct Active {
    GenerationId generation;
    InstanceId instance;
    QString dll;
    ServiceRef<ai::MaterialToolPort> reader;
};

/** @brief 对照操作系统的已映射文件，禁止只看安装目录或同名 DLL。 */
void verifyImage(const QString& path, const QString& digest)
{
#ifdef Q_OS_WIN
    const auto native = QDir::toNativeSeparators(path).toStdWString();
    const auto image = GetModuleHandleW(native.c_str());
    CHECK(image);
    std::wstring buffer(32768, L'\0');
    const auto length = GetModuleFileNameW(image, buffer.data(), static_cast<DWORD>(buffer.size()));
    CHECK(length && length < buffer.size());
    buffer.resize(length);
    CHECK(QFileInfo(QString::fromStdWString(buffer)) == QFileInfo(path));
#endif
    QFile file(path);
    CHECK(file.open(QIODevice::ReadOnly));
    CHECK(QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256).toHex() == digest.toLatin1());
}

/** @brief 要求安装器、宿主驻留表、内核和 Windows 实际映射指向同一目标。 */
Active inspect(Workbench& bench, const extensions::Package& installed, const extensions::Package& running)
{
    const auto controls = bench.extensionControls();
    const bool pending = running.packageHash != installed.packageHash;
    const auto list = controls->list().value();
    const auto row = std::find_if(list.begin(), list.end(), [](const auto& entry) { return entry.id == moduleId; });
    CHECK(row != list.end() && row->packageHash == installed.packageHash && row->version == installed.version);
    CHECK(row->instances == 1 && !row->missing && row->pending == pending);
    CHECK(row->enablement == ui::ExtensionEnablement::Enabled);
    const auto state = bench.lifecycle()->inspect(moduleId).value();
    CHECK(state.running == host::Running::Active && state.runningVersion == running.version.toStdString());
    CHECK(state.installedHash == installed.packageHash.toStdString() && state.instances.size() == 1);
    CHECK(pending ? state.update == host::UpdateState::RestartRequired : !state.nextVersion);
    const auto sources = controls->outputSources().value();
    CHECK(std::count_if(sources.begin(), sources.end(), [&](const auto& source) {
        return source.moduleId == moduleId && source.pluginId == "loom.ai.tool.materials" &&
               source.moduleVersion == running.version.toStdString() && source.generation == state.generation &&
               source.runtime == state.runtime;
    }) == 1);
    QString path;
    const auto images = module::ModuleManager{}.snapshot().value();
    for (const auto& image : images) {
        if (image.manifest.moduleId != moduleId || image.role != module::GenerationRole::Current) continue;
        CHECK(path.isEmpty() && image.generation == state.generation);
        CHECK(image.manifest.moduleVersion == running.version.toStdString() && image.manifest.sha256 == running.sha256.toStdString());
        path = QString::fromStdString(image.libraryPath);
    }
    CHECK(!path.isEmpty());
    verifyImage(path, running.sha256);
    const auto instance = state.instances.front().instance;
    const auto reader = bench.kernel->services().find<ai::MaterialToolPort>({ai::materialsKey}).value();
    std::cout << "MAT pid=" << QCoreApplication::applicationPid() << " installed=" << installed.version.toStdString()
              << " running=" << running.version.toStdString() << " pending=" << pending
              << " generation=" << state.generation.value() << " instance=" << instance.value()
              << " dll=" << running.sha256.toStdString() << " service=" << readerId(reader).toStdString() << std::endl;
    return {state.generation, instance, path, reader};
}

/** @brief 核对真实服务图。Harness 保留原连接及父节点，只有激活代次前进。 */
std::optional<InstanceSnapshot> inspectBindings(Kernel& kernel, const Active& active, bool harness,
                                                const std::optional<InstanceSnapshot>& prior = {})
{
    const auto graph = kernel.services().dependencyGraph().value();
    const auto tree = kernel.snapshot(KernelView::Tree).value();
    const auto binding = std::find_if(graph.bindings.begin(), graph.bindings.end(), [](const auto& row) {
        return row.binding.key.name == ai::materialsKey && row.binding.state == BindingState::Published;
    });
    CHECK(binding != graph.bindings.end() && binding->managedProvider && binding->provider == active.instance);
    CHECK(binding->consumers.size() == (harness ? 2u : 1u));
    std::optional<InstanceSnapshot> leaf;
    for (const auto& consumer : binding->consumers) {
        const auto row = std::find_if(tree.instances.begin(), tree.instances.end(), [&](const auto& entry) {
            return entry.instance == consumer.instance;
        });
        CHECK(consumer.managed && row != tree.instances.end() && row->state == InstanceState::Active);
        CHECK(row->epoch == consumer.epoch && !consumer.activeCalls);
        if (!row->parent.valid()) continue;
        CHECK(!leaf);
        leaf = *row;
    }
    CHECK(leaf.has_value() == harness);
    if (prior) CHECK(leaf && leaf->instance == prior->instance && leaf->parent == prior->parent && leaf->epoch > prior->epoch);
    if (leaf) std::cout << "MAT connection=" << leaf->instance.value() << " parent=" << leaf->parent.value()
                        << " epoch=" << leaf->epoch << " provider=" << active.instance.value() << std::endl;
    return leaf;
}

/** @brief 以用户实际可见的管理器审阅样本，保留当次影响范围。 */
ui::ExtensionPreview review(Workbench& bench, const QString& path)
{
    const auto preview = completed(bench.extensionControls()->preview(path))->value();
    CHECK(!preview.sha256.isEmpty() && preview.companions.empty());
    std::cout << "MAT preview=" << QFileInfo(path).baseName().toStdString() << " package=" << preview.sha256.toStdString()
              << " pending=" << preview.item.pending << " waiting=" << preview.waitingForIdle
              << " affected=" << preview.affectedInstances.size() << std::endl;
    return preview;
}

/** @brief 审阅不得改变作用域。占用真实租约期间禁止切换，取消必须保持旧服务。 */
void cancelWhileBusy(Workbench& bench, const Active& previous, const QString& path, const ui::ExtensionPreview& idle)
{
    const auto controls = bench.extensionControls();
    const auto id = readerId(previous.reader);
    auto changed = idle;
    changed.impactFingerprint.clear();
    CHECK(!settled(controls->installReviewed(changed))->hasValue());
    changed = idle;
    changed.affectedInstances.clear();
    CHECK(!settled(controls->installReviewed(changed))->hasValue());
    Promise<void> release;
    const auto call = previous.reader.invoke([&](ai::MaterialToolPort&) { return release.task(); });
    try {
        const auto busy = review(bench, path);
        CHECK(busy.waitingForIdle && busy.impactFingerprint == idle.impactFingerprint);
        const auto pending = controls->installReviewed(busy);
        const auto state = bench.lifecycle()->inspect(moduleId).value();
        CHECK(state.operation && state.update == host::UpdateState::Waiting && state.nextVersion == "0.6.1");
        CHECK(bench.lifecycle()->cancel(*state.operation).hasValue());
        const auto cancelled = settled(pending);
        CHECK(!cancelled->hasValue() && cancelled->error().code == ErrorCode::OperationCancelled);
        CHECK(!bench.activeOperation() && !call.isReady());
        CHECK(bench.lifecycle()->observe(*state.operation).value().phase == host::Phase::Cancelled);
    } catch (...) {
        release.resolve();
        throw;
    }
    CHECK(release.resolve());
    completed(call);
    CHECK(readerId(previous.reader) == id);
    std::cout << "MAT reviewTamperingRejected=2 waitingCancelled=1 originalService=ok" << std::endl;
}

/** @brief 候选失败时同时检查宿主终态与底层错误，避免把预检拒绝误当成已执行回退。 */
host::OperationSnapshot replace(Workbench& bench, const ui::ExtensionPreview& preview, const Active& current, bool success)
{
    Promise<void> release;
    std::optional<Task<void>> held;
    if (success) held = current.reader.invoke([&](ai::MaterialToolPort&) { return release.task(); });
    const auto task = bench.extensionControls()->installReviewed(preview);
    const auto operation = bench.activeOperation();
    if (held) {
        // 在审阅后才出现的调用也必须阻塞换版。跨越多个宿主轮询周期后释放租约。
        QEventLoop loop;
        QTimer::singleShot(60, &loop, &QEventLoop::quit);
        loop.exec();
        const auto waiting = bench.lifecycle()->inspect(moduleId);
        const bool blocked = !task.isReady() && !held->isReady();
        CHECK(release.resolve());
        completed(*held);
        CHECK(blocked && waiting.hasValue() && waiting.value().update == host::UpdateState::Waiting);
        CHECK(waiting.value().generation == current.generation);
        std::cout << "MAT waitingAfterReview=1 released=1" << std::endl;
    }
    if (!operation) completed(task);
    CHECK(operation && operation->request.action == host::Action::Update);
    const auto receipt = bench.lifecycle()->completion(operation->id).value();
    const auto result = settled(task);
    if (!result->hasValue()) {
        std::cout << "MAT rejected operation=" << operation->id.value() << " " << result->error().phase
                  << " " << result->error().message << std::endl;
        for (const auto& cause : result->error().causes) std::cout << "MAT cause=" << cause.message << std::endl;
    }
    CHECK(result->hasValue() == success && !bench.activeOperation());
    CHECK(receipt.isReady() && receipt.tryResult()->hasValue() == success);
    const auto final = bench.lifecycle()->observe(operation->id).value();
    CHECK(final.phase == (success ? host::Phase::Applied : host::Phase::Failed));
    if (!success) {
        CHECK(final.error && final.error->code == ErrorCode::ActivationFailed && final.error->operation.valid());
        CHECK(!final.error->causes.empty() && final.error->causes.front().code == ErrorCode::ActivationFailed);
        CHECK(final.error->causes.front().message == "materials fixture activation rejected");
    }
    return final;
}

/** @brief 换版和恢复记录必须属于同一操作，并各自对应退役和恢复的真实实例。 */
void recovery(Workbench& bench, const host::OperationSnapshot& failed, const Active& previous, const Active& restored)
{
    const auto rows = bench.desktop()->output()->snapshot().value();
    const auto receipt = [&](const std::string& action, InstanceId instance, const std::string& error) {
        const auto prefix = "runtime receipt=" + action + " operation=" + std::to_string(failed.error->operation.value()) +
            " related=" + std::to_string(failed.id.value()) + " ";
        const auto suffix = " instance=" + std::to_string(instance.value()) + " error=" + error;
        return std::any_of(rows.begin(), rows.end(), [&](const auto& row) {
            return row.text.rfind(prefix, 0) == 0 && row.text.find(suffix) != std::string::npos;
        });
    };
    CHECK(receipt("Replacement", previous.instance, "ActivationFailed"));
    CHECK(receipt("Recovery", restored.instance, "none"));
    CHECK(restored.instance != previous.instance && restored.generation == previous.generation && restored.dll == previous.dll);
    std::cout << "MAT activationFailed=1 recovered=1 related=" << failed.id.value()
              << " replacement=" << failed.error->operation.value() << std::endl;
}
} // namespace

/** @brief 所有步骤通过同一管理入口，只有迁移与持久化检查跨进程。 */
void exercise(Workbench& bench, const QDir& samples, const QString& step, bool harness)
{
    const auto work = samples.filePath(QCoreApplication::applicationName());
    CHECK(QDir().mkpath(work));
    completed(bench.open(std::nullopt, work));
    CHECK(bench.desktop() && !bench.workspaceOpeningError());
    bench.showDesktop([] {}).value();
    bench.confirmDesktopStartup().value();
    completed(bench.applyInitial().settled);
    bench.confirmBundledStartup().value();
    const auto controls = bench.extensionControls();
    CHECK(controls && controls->outputSources && controls->preview && controls->installReviewed && bench.lifecycle());
    const auto archive = [&](const QString& name) { return samples.filePath(name + ".pluginpkg"); };
    const auto package = [&](const QString& name, const QString& version) {
        const auto entry = extensions::Catalog::preview(archive(name)).value();
        CHECK(entry.moduleId == moduleId && entry.pluginId == "loom.ai.tool.materials" && entry.version == version);
        CHECK(entry.workbenchContract == "9" && !entry.stateTransfer);
        CHECK(entry.lifecycle == (name == "old" ? "restartOnly" : "replaceWhenIdle"));
        return entry;
    };
    const auto a = package("first", "0.6.0");
    if (step == "migrate") {
        const auto old = package("old", "0.5.0");
        completed(controls->installReviewed(review(bench, archive("old"))));
        const auto before = inspect(bench, old, old);
        const auto update = review(bench, archive("first"));
        CHECK(update.installedHash == old.packageHash && update.impactFingerprint.isEmpty());
        completed(controls->installReviewed(update));
        const auto after = inspect(bench, a, old);
        CHECK(before.instance == after.instance && before.generation == after.generation);
        CHECK(readerId(before.reader) == readerId(after.reader));
        return;
    }

    const auto b = package("next", "0.6.1");
    CHECK(a.packageHash != b.packageHash && a.sha256 != b.sha256);
    const auto kernel = bench.kernel;
    const auto session = bench.session;
    const auto pid = QCoreApplication::applicationPid();
    const auto source = harness ? mountOwner(*kernel) : nullptr;
    mountSubscription(*kernel);
    if (step == "reopen") {
        const auto reopened = inspect(bench, b, b);
        read(*kernel, source.get(), "reopen");
        inspectBindings(*kernel, reopened, harness);
        return;
    }
    CHECK(step == "live");
    const auto previous = inspect(bench, a, a);
    if (harness) {
        const auto consumer = review(bench, archive("harness"));
        CHECK(consumer.item.id == "org.loom.ai.harness" && consumer.item.version == "0.18.0");
        completed(controls->installReviewed(consumer));
    }
    const auto first = read(*kernel, source.get(), "first");
    const auto oldBinding = inspectBindings(*kernel, previous, harness);
    const auto next = review(bench, archive("next"));
    CHECK(!next.item.pending && !next.waitingForIdle && next.installedHash == a.packageHash);
    CHECK(next.impactFingerprint.size() == 64 && next.affectedInstances.size() == (harness ? 3 : 2));
    cancelWhileBusy(bench, previous, archive("next"), next);
    const auto checkOldGrant = awaitRevocation(*kernel, source, "grant-first", first);
    replace(bench, review(bench, archive("next")), previous, true);
    checkOldGrant();
    const auto current = inspect(bench, b, b);
    CHECK(bench.lifecycle()->inspect(moduleId).value().update == host::UpdateState::Applied);
    CHECK(current.generation != previous.generation && current.instance != previous.instance && current.dll != previous.dll);
    CHECK(!previous.reader.withService([](ai::MaterialToolPort&) {}).hasValue());
    CHECK(pid == QCoreApplication::applicationPid() && kernel == bench.kernel && session == bench.session);
    CHECK(!settled(controls->installReviewed(next))->hasValue());
    const auto second = read(*kernel, source.get(), "next", &first);
    const auto newBinding = inspectBindings(*kernel, current, harness, oldBinding);
    const auto downgrade = review(bench, archive("first"));
    CHECK(downgrade.impactFingerprint.isEmpty() && !downgrade.waitingForIdle && downgrade.installedHash == b.packageHash);
    const auto broken = package("failed", "0.6.2");
    const auto failure = review(bench, archive("failed"));
    CHECK(failure.installedHash == b.packageHash && failure.sha256 == broken.packageHash && failure.impactFingerprint.size() == 64);
    const auto revision = session->snapshot().value().coordinator.desiredRevision;
    const auto checkNextGrant = awaitRevocation(*kernel, source, "grant-next", second);
    const auto failed = replace(bench, failure, current, false);
    checkNextGrant();
    const auto restored = inspect(bench, b, b);
    CHECK(bench.lifecycle()->inspect(moduleId).value().update == host::UpdateState::Failed);
    CHECK(!current.reader.withService([](ai::MaterialToolPort&) {}).hasValue());
    CHECK(pid == QCoreApplication::applicationPid() && kernel == bench.kernel && session == bench.session);
    CHECK(session->snapshot().value().coordinator.desiredRevision == revision);
    recovery(bench, failed, current, restored);
    read(*kernel, source.get(), "restored", &second);
    inspectBindings(*kernel, restored, harness, newBinding);
}
} // namespace pilot

/** @brief 仅允许一轮测试使用随机档案。正常退出必须等待全部服务静止。 */
int main(int argc, char** argv)
{
    using namespace pilot;
    try {
        QApplication app(argc, argv);
        app.setQuitOnLastWindowClosed(false);
        app.setOrganizationName("LoomTest");
        QStandardPaths::setTestModeEnabled(true);
        const auto args = app.arguments();
        CHECK(args.size() == 5 && (args[4] == "direct" || args[4] == "harness"));
        CHECK(QRegularExpression("^Materials-[a-f0-9]{32}$").match(args[2]).hasMatch());
        app.setApplicationName(args[2]);
        app.setApplicationVersion(PLUGIN_RUNTIME_PRODUCT_VERSION);
        const QDir data(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
        CHECK(data.dirName() == args[2] && (args[3] != "migrate" || !data.exists()));
        applyBrand(app, QDir(app.applicationDirPath() + "/system/branding"), QDir(data.filePath("branding")));
        Workbench bench;
        exercise(bench, QDir(args[1]), args[3], args[4] == "harness");
        completed(bench.close());
        bench.scheduler->close().value();
        CHECK(bench.closePhase() == ClosePhase::Closed);
        std::cout << "MAT PASS " << args[4].toStdString() << " " << args[3].toStdString() << std::endl;
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << "MAT FAIL " << error.what() << std::endl;
        return EXIT_FAILURE;
    }
}
