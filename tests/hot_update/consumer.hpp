/** @file consumer.hpp
 * @brief 只保留代号和弱引用，旧消费者不应延长模块的业务寿命。
 */
#pragma once
#include "check.hpp"
#include <functional>

namespace pilot {
/** @brief 直接消费者由内核挂载，声明必需依赖并只使用激活时取得的引用。 */
struct Subscription {
    ServiceRef<ai::MaterialToolPort> reader;
    QString generation;
};

/** @brief 测试资料所有者。只有精确匹配的一次性授权能够取回合成内容。 */
struct Owner;
/** @brief 在测试进程中只注册一次所有者，重绑前后复用同一份快照。 */
std::shared_ptr<Owner> mountOwner(Kernel& kernel);
/** @brief 挂载独立的直接消费者。安装 Harness 时同时核对两种订阅方式。 */
void mountSubscription(Kernel& kernel);
/** @brief 持有上次成功读取的消费者引用与业务代号。 */
struct Reading {
    ServiceRef<Subscription> subscription;
    QString generation;
    QString harnessGeneration;
};
/** @brief 留下一个未完成审批的旧代动作。返回的检查在切换后确认票据被撤销。 */
std::function<void()> awaitRevocation(Kernel& kernel, const std::shared_ptr<Owner>& owner,
                                      const QString& action, const Reading& current);
/** @brief 使用两个消费者发起读取，旧代动作必须在索取授权之前被拒绝。 */
Reading read(Kernel& kernel, Owner* owner, const QString& action, const Reading* stale = nullptr);
} // namespace pilot
