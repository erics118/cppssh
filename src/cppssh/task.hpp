#pragma once

#include <coroutine>
#include <exception>
#include <utility>

namespace cppssh {

// coroutine return type for connection handlers
class Task {
   public:
    struct promise_type {
        std::exception_ptr exc;

        Task get_return_object() {
            return Task{std::coroutine_handle<promise_type>::from_promise(*this)};
        }
        std::suspend_always initial_suspend() noexcept { return {}; }
        std::suspend_always final_suspend() noexcept { return {}; }
        void return_void() noexcept {}
        void unhandled_exception() noexcept { exc = std::current_exception(); }
    };

    Task() = default;

    explicit Task(std::coroutine_handle<promise_type> h) noexcept : handle_(h) {}
    ~Task() {
        if (handle_) handle_.destroy();
    }

    Task(const Task&) = delete;
    Task& operator=(const Task&) = delete;

    Task(Task&& o) noexcept : handle_(std::exchange(o.handle_, {})) {}
    Task& operator=(Task&& o) noexcept {
        if (this != &o) {
            if (handle_) handle_.destroy();
            handle_ = std::exchange(o.handle_, {});
        }
        return *this;
    }

    // resume the handler coroutine
    void resume() { handle_.resume(); }

    // has the coroutine reached its final suspend point
    [[nodiscard]] bool done() const { return handle_.done(); }

    // rethrow a stored unhandled exception, if exists
    void rethrow_if_error() const {
        if (handle_ && handle_.promise().exc) {
            std::rethrow_exception(handle_.promise().exc);
        }
    }

    explicit operator bool() const { return handle_ != nullptr; }

   private:
    std::coroutine_handle<promise_type> handle_;
};

}  // namespace cppssh
