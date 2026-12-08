#include "service.hpp"
#include <plugin_runtime/kernel.hpp>
#include <plugin_runtime/qt/scheduler.hpp>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QElapsedTimer>
#include <iostream>
#include <stdexcept>

using namespace plugin_runtime;
using namespace loom_ai::ports;

static void check(bool value, const char* message)
{
    if (!value) throw std::runtime_error(message);
}

template<class T> static auto resultOf(const plugin_runtime::Task<T>& task)
{
    QElapsedTimer timer;
    timer.start();
    while (!task.isReady() && timer.elapsed() < 5000) QCoreApplication::processEvents();
    check(task.isReady(), "runtime task timed out");
    return task.tryResult();
}

template<class T> static void settle(const plugin_runtime::Task<T>& task)
{
    check(resultOf(task)->hasValue(), "runtime task failed");
}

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
        for (int iteration = 0; iteration < 2; ++iteration) {
            QElapsedTimer publishTimer;
            publishTimer.start();
            while (!kernel.services().find<MaterialToolPort>({materialsKey}).hasValue() && publishTimer.elapsed() < 5000)
                QCoreApplication::processEvents();
            auto binding = kernel.services().find<MaterialToolPort>({materialsKey});
            check(binding.hasValue(), "missing material tool");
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
            snapshot.bytes.append("!");
            auto corrupt = binding.value().invoke([&](MaterialToolPort& service) { return service.read(snapshot, {}, output); });
            check(!resultOf(corrupt)->hasValue(), "bad digest accepted");
            CancellationSource cancel;
            cancel.requestCancel();
            auto stopped = binding.value().invoke([&](MaterialToolPort& service) { return service.read(snapshot, cancel.token(), output); });
            check(!resultOf(stopped)->hasValue(), "cancelled read accepted");
            settle(first.stop());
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
