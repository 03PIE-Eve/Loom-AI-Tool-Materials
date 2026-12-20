/** @file check.hpp
 * @brief 在真实 Qt 事件循环中等待结算，保留错误阶段与失败断言。
 */
#pragma once
#include <plugin_runtime/kernel.hpp>
#include <loom_ai/ports.hpp>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QTimer>
#include <iostream>
#include <stdexcept>

#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(std::string(__FILE__) + ":" + \
    std::to_string(__LINE__) + " " #expr); } while (false)

namespace pilot {
using namespace plugin_runtime;
namespace ai = loom_ai::ports;
constexpr auto moduleId = "org.loom.ai.tool.materials";

/** @brief 只在任务尚未结束时推进调度器，避免丢失同步拒绝。 */
template<class T> auto settled(const Task<T>& task)
{
    QElapsedTimer elapsed;
    elapsed.start();
    while (!task.isReady()) {
        CHECK(elapsed.elapsed() < 30000);
        QEventLoop loop;
        QTimer::singleShot(5, &loop, &QEventLoop::quit);
        loop.exec();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    auto result = task.tryResult();
    CHECK(result);
    return result;
}

/** @brief 只接受真正成功的终态，不以提交动作代替验收。 */
template<class T> auto completed(const Task<T>& task)
{
    const auto result = settled(task);
    if (!result->hasValue()) throw std::runtime_error(result->error().phase + " " + result->error().message);
    return result;
}

/** @brief 检查实际服务代号，无可用服务时立即失败。 */
inline QString readerId(const ServiceRef<ai::MaterialToolPort>& ref)
{
    QString id;
    CHECK(ref.withService([&](ai::MaterialToolPort& tool) {
        const auto description = tool.describe();
        CHECK(description.name == "read_material");
        id = description.generation;
    }).hasValue());
    CHECK(!id.isEmpty());
    return id;
}
} // namespace pilot
