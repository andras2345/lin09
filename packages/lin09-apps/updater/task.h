// SPDX-License-Identifier: GPL-2.0-or-later
// Functions that wait for an answer without holding up the program: they go on where they stopped when it is there.
#pragma once
#include <coroutine>
#include <exception>
#include <functional>
#include <utility>

namespace Async
{
/// What such a function returns: "co_await" waits for its end and gives its result.
/// It starts at once. When this object goes away before the end, the function is dropped where it waits.
template<typename T>
class Task
{
public:
    struct promise_type {
        T value{};
        std::coroutine_handle<> caller;
        Task get_return_object() { return Task(std::coroutine_handle<promise_type>::from_promise(*this)); }
        std::suspend_never initial_suspend() noexcept { return {}; }
        auto final_suspend() noexcept
        {
            struct Back {
                bool await_ready() noexcept { return false; }
                std::coroutine_handle<> await_suspend(std::coroutine_handle<promise_type> h) noexcept { return h.promise().caller ? h.promise().caller : std::noop_coroutine(); }
                void await_resume() noexcept {}
            };
            return Back{};
        }
        void return_value(T v) { value = std::move(v); }
        void unhandled_exception() { std::terminate(); }
    };

    Task() = default;
    explicit Task(std::coroutine_handle<promise_type> h) : m_h(h) {}
    Task(Task &&o) noexcept : m_h(std::exchange(o.m_h, {})) {}
    Task &operator=(Task &&o) noexcept
    {
        std::swap(m_h, o.m_h);
        return *this;
    }
    ~Task()
    {
        if (m_h)
            m_h.destroy();
    }

    bool await_ready() const { return m_h.done(); }
    void await_suspend(std::coroutine_handle<> caller) { m_h.promise().caller = caller; }
    T await_resume() { return std::move(m_h.promise().value); }

private:
    std::coroutine_handle<promise_type> m_h;
};

/// Waits for something that answers by calling a function. It must not call it at once, but only from the event loop.
template<typename T>
struct Answer {
    std::function<void(std::function<void(T)> then)> ask;
    T value{};
    bool await_ready() const { return false; }
    void await_suspend(std::coroutine_handle<> h)
    {
        ask([this, h](T v) {
            value = std::move(v);
            h.resume();
        });
    }
    T await_resume() { return std::move(value); }
};
}
