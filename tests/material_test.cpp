/** @file material_test.cpp
 * @brief 在 Qt 调度器上检查快照、取消和跨代访问边界。
 */
#include "service.hpp"
#include <plugin_runtime/kernel.hpp>
#include <plugin_runtime/qt/scheduler.hpp>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QElapsedTimer>
#include <iostream>
#include <optional>
#include <stdexcept>

using namespace plugin_runtime;
using namespace loom_ai::ports;

/** @brief 条件不满足时报告具体失败原因。 */
static void check(bool value, const char* message)
{
    if (!value) throw std::runtime_error(message);
}

/** @brief 等待 Qt 所在线程结算任务，防止测试无限阻塞。 */
template<class T> static auto resultOf(const plugin_runtime::Task<T>& task)
{
    QElapsedTimer timer;
    timer.start();
    while (!task.isReady() && timer.elapsed() < 5000) QCoreApplication::processEvents();
    check(task.isReady(), "runtime task timed out");
    return task.tryResult();
}

/** @brief 检查要求成功的异步操作。 */
template<class T> static void settle(const plugin_runtime::Task<T>& task)
{
    check(resultOf(task)->hasValue(), "runtime task failed");
}

/** @brief 用同一插件定义挂载两次，旧引用不得访问重新发布的服务。 */
int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    try {
        auto scheduler = std::make_shared<qt::QtScheduler>();
        Kernel kernel(scheduler);
        auto runtime = kernel.registerPlugin("materials", activateMaterials).value();
        auto first = kernel.mount(runtime).value();
        settle(first.whenActiveAfter());
        QString generation;
        std::optional<ServiceRef<MaterialToolPort>> retired;
        for (int iteration = 0; iteration < 2; ++iteration) {
            QElapsedTimer publishTimer;
            publishTimer.start();
            while (!kernel.services().find<MaterialToolPort>({materialsKey}).hasValue() && publishTimer.elapsed() < 5000)
                QCoreApplication::processEvents();
            auto binding = kernel.services().find<MaterialToolPort>({materialsKey});
            check(binding.hasValue(), "missing material tool");
            if (retired) check(!retired->withService([](MaterialToolPort&) {}).hasValue(), "old binding revived");
            Material snapshot{"m1", "review.md", "hello", QCryptographicHash::hash("hello", QCryptographicHash::Sha256).toHex()};
            auto output = std::make_shared<ToolReply>();
            auto read = binding.value().invoke([&](MaterialToolPort& service) {
                const auto description = service.describe();
                check(description.name == "read_material" && description.generation != generation, "stale description");
                generation = description.generation;
                return service.read(snapshot, {}, output);
            });
            settle(read);
            check(output->text == "hello" && output->references == QStringList{"m1"}, "incorrect read result");
            *output = {};
            snapshot.bytes.append("!");
            auto corrupt = binding.value().invoke([&](MaterialToolPort& service) { return service.read(snapshot, {}, output); });
            const auto invalid = resultOf(corrupt);
            check(!invalid->hasValue() && invalid->error().code == ErrorCode::InvalidArgument &&
                  output->text.isEmpty() && output->references.isEmpty(), "bad digest accepted");
            snapshot.bytes.chop(1);
            CancellationSource cancel;
            cancel.requestCancel();
            auto stopped = binding.value().invoke([&](MaterialToolPort& service) { return service.read(snapshot, cancel.token(), output); });
            const auto cancelled = resultOf(stopped);
            check(!cancelled->hasValue() && cancelled->error().code == ErrorCode::OperationCancelled &&
                  output->text.isEmpty() && output->references.isEmpty(), "cancelled read accepted");
            retired = binding.value();
            check(resultOf(first.stop())->value().quiescent, "material tool did not drain");
            check(!kernel.services().find<MaterialToolPort>({materialsKey}).hasValue(), "retired tool still exported");
            if (iteration == 0) {
                first = kernel.mount(runtime).value();
                settle(first.whenActiveAfter());
            }
        }
        check(resultOf(kernel.close())->value().quiescent, "kernel failed to drain");
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
