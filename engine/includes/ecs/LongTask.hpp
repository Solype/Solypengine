#pragma once

#include <coroutine>
#include <cstdint>
#include <exception>
#include <limits>
#include <utility>

namespace ecs {

// A long calculation, some of it each tick: what would take longer than a tick
// all at once. Written as it would be otherwise, `co_yield`ing now and then how
// much was done since the last time, in whatever unit suits it (cells, nodes).
//
//   ecs::LongTask fill(Map& map)
//   {
//       for (Row& row : map.rows) {
//           work_out(row);
//           co_yield row.size();
//       }
//   }
//
//   _task = fill(map);            // nothing is done yet
//   if (_task.advance(5000))      // each tick, 5000 cells or a bit more
//       show(map);                // once: the tick it ends
//
// How much is counted, not how long it took: the same is done in the same tick
// on every machine, however fast, which prediction and replays need. A part
// isn't cut: the longest one is the least a tick takes.
//
// One inside another: `for (LongTask part = inner(); !part.advance(1);) co_yield part.last();`.
//
// It lives on between two ticks, so do its parameters: those taken by reference
// must too, and stay where they are (a member function's object as well). What
// it reads may change meanwhile. Dropped, or replaced, it stops where it was.
// Kept by a game or a plugin, it must be gone before that library is unloaded.
class LongTask {
public:
    struct promise_type {
        std::uint64_t did = 0;
        std::exception_ptr thrown;

        LongTask get_return_object() { return LongTask(std::coroutine_handle<promise_type>::from_promise(*this)); }
        std::suspend_always initial_suspend() noexcept { return {}; }
        std::suspend_always final_suspend() noexcept { return {}; }
        std::suspend_always yield_value(std::uint64_t amount) noexcept
        {
            did = amount;
            return {};
        }
        void return_void() noexcept {}
        void unhandled_exception() noexcept { thrown = std::current_exception(); }
    };

    LongTask() = default;
    LongTask(LongTask&& other) noexcept : _handle(std::exchange(other._handle, {})) {}
    LongTask& operator=(LongTask&& other) noexcept
    {
        if (this != &other) {
            drop();
            _handle = std::exchange(other._handle, {});
        }
        return *this;
    }
    ~LongTask() { drop(); }

    // Nothing to do, or nothing left.
    bool done() const { return !_handle || _handle.done(); }
    // Goes on until that much is done. True if it ended there: once for each task.
    // What it throws comes out here, and it is over.
    bool advance(std::uint64_t amount)
    {
        if (done())
            return false;
        for (std::uint64_t did = 0; did < amount || did == 0;) {
            _handle.promise().did = 0;
            _handle.resume();
            if (_handle.done()) {
                std::exception_ptr const thrown = _handle.promise().thrown;
                drop();
                if (thrown)
                    std::rethrow_exception(thrown);
                return true;
            }
            // Something, or a part that did nothing would never end the tick.
            did += _handle.promise().did == 0 ? 1 : _handle.promise().did;
        }
        return false;
    }
    // How much the last part said it did.
    std::uint64_t last() const { return _handle ? _handle.promise().did : 0; }
    // All that is left, now.
    bool finish() { return advance(std::numeric_limits<std::uint64_t>::max()); }

private:
    explicit LongTask(std::coroutine_handle<promise_type> handle) : _handle(handle) {}
    void drop()
    {
        if (_handle)
            std::exchange(_handle, {}).destroy();
    }

    std::coroutine_handle<promise_type> _handle;
};

}
