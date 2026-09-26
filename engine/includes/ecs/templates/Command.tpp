#pragma once
#include "../Command.hpp"
#include "../Query.hpp"
#include "../Registry.hpp"
#include "../ThreadPool/ThreadPool.hpp"
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <tuple>
#include <type_traits>
#include <vector>

namespace ecs::detail {
// Below this many items in one chunk, the dispatch cost of handing that
// chunk to another thread (lock the work queue, push, wake a worker) is
// bigger than just doing the work inline — measured on this engine's own
// systems: a single task's dispatch overhead runs several microseconds,
// which a chunk this size of typical per-entity work (a few float ops to
// maybe a dozen) doesn't come close to costing. Picked as a floor, not a
// tuned constant — the exact crossover depends on what func actually
// does, but this keeps small workloads (this engine's current scale)
// from ever touching the thread pool at all, while still parallelizing
// once there's enough of them.
inline constexpr std::size_t kMinChunkSize = 256;
}

template <typename... Components>
ecs::entity ecs::Command::create_entity(Components &&...comps)
{
    // reserve_entity() takes registry's own _entity_stack_mutex — already
    // safe to call from several entities' foreach() tasks at once.
    ecs::entity e = _reg.reserve_entity();

    auto op = [e, args = std::make_tuple(std::move(comps)...)](ecs::registry &reg) {
        std::apply([&reg, e](auto&&... comps)
        {
            (reg.emplace_component<std::decay_t<decltype(comps)>>(e, std::forward<decltype(comps)>(comps)), ...);
        }, std::move(args));
    };
    {
        std::lock_guard<std::mutex> lock(_mutex);
        _create_ops.push_back(std::move(op));
    }

    return e;
}

template <typename T>
void ecs::Command::add_component(entity e, T component)
{
    auto op = [e, component = std::move(component)](registry& reg) mutable
    {
        reg.emplace_component<T>(e, std::move(component));
    };
    std::lock_guard<std::mutex> lock(_mutex);
    _create_ops.emplace_back(std::move(op));
}

template <typename Func>
void ecs::Command::parallel_for(std::size_t count, Func &&func)
{
    static_assert(std::is_invocable_v<Func, std::size_t>,
        "Command::parallel_for: func must be callable as func(std::size_t index)");

    if (count == 0)
        return;

    threadpool::ThreadPool &pool = _reg.foreach_pool();

    // One task per CHUNK of indices, not one per index — dispatch cost is
    // per task, so batching many items into each one is what makes
    // parallelizing pay for itself instead of costing more than it
    // saves (see kMinChunkSize). Never more chunks than there is work to
    // fill them, and never more than there are workers to run them.
    std::size_t const chunk_count = std::clamp(
        count / detail::kMinChunkSize, std::size_t{1}, std::max(pool.thread_count(), std::size_t{1}));

    if (chunk_count <= 1) {
        // Not worth a single trip through the pool: run inline, on the
        // calling thread, skipping the lock/queue/wake and the
        // atomic+mutex+condition_variable barrier setup entirely.
        for (std::size_t i = 0; i < count; ++i)
            func(i);
        return;
    }

    std::size_t const chunk_size = (count + chunk_count - 1) / chunk_count;

    // Own completion barrier rather than ThreadPool::wait_until_complete()
    // — that waits for the *whole* pool to go idle, which would also
    // block on any other, unrelated parallel_for()/foreach() batch
    // another system happens to have in flight on the same pool right
    // now.
    std::atomic<std::size_t> remaining{chunk_count};
    std::mutex done_mutex;
    std::condition_variable done_cv;

    for (std::size_t c = 0; c < chunk_count; ++c) {
        std::size_t const begin = c * chunk_size;
        std::size_t const end = std::min(count, begin + chunk_size);
        pool.add_task([&func, begin, end, &remaining, &done_mutex, &done_cv]() {
            for (std::size_t i = begin; i < end; ++i)
                func(i);
            if (remaining.fetch_sub(1, std::memory_order_acq_rel) == 1) {
                std::lock_guard<std::mutex> lock(done_mutex);
                done_cv.notify_one();
            }
        });
    }

    std::unique_lock<std::mutex> lock(done_mutex);
    done_cv.wait(lock, [&remaining]() { return remaining.load(std::memory_order_acquire) == 0; });
}

template <typename... Components, typename Func>
void ecs::Command::foreach(Func &&func)
{
    static_assert(std::is_invocable_v<Func, entity, Components&...>,
        "Command::foreach<Components...>: func must be callable as func(entity, Components&...)");

    using Item = std::tuple<entity, Components&...>;

    ecs::Query<Components...> query(_reg.template get_components<Components>()...);
    std::vector<Item> items(query.begin(), query.end());

    parallel_for(items.size(), [&func, &items](std::size_t i) {
        std::apply(func, items[i]);
    });
}
