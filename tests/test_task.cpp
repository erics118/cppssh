#include <doctest/doctest.h>

#include <cppssh/task.hpp>
#include <string>
#include <vector>

using cppssh::Task;

namespace {

struct State {
    bool resumed{};
    std::vector<std::string> log;
    std::coroutine_handle<> slot;
};

// awaiter that suspends until manually resumed
struct ManualAwaiter {
    State& state;

    bool await_ready() const noexcept { return false; }
    void await_suspend(std::coroutine_handle<> h) noexcept { state.slot = h; }
    void await_resume() const noexcept { state.resumed = true; }
};

Task make_task(State& state) {
    state.log.emplace_back("start");
    co_await ManualAwaiter{state};
    state.log.emplace_back("end");
}

Task throwing_task() {
    throw std::runtime_error("boom");
    co_return;
}

}  // namespace

TEST_CASE("Task starts suspended and resumes to completion") {
    State state;

    Task t = make_task(state);
    // initial_suspend is suspend_always bc body has not yet run
    CHECK(state.log.empty());
    CHECK_FALSE(t.done());

    // runs to the co_await suspension
    t.resume();
    CHECK(state.log == std::vector<std::string>{"start"});
    CHECK_FALSE(t.done());

    // resume the manual awaiter
    state.slot.resume();
    CHECK(state.resumed);
    CHECK(state.log == std::vector<std::string>{"start", "end"});
    CHECK(t.done());
}

TEST_CASE("Task captures an unhandled exception") {
    Task t = throwing_task();

    // body runs, throws, promise stores it
    t.resume();
    CHECK(t.done());
    CHECK_THROWS_AS(t.rethrow_if_error(), std::runtime_error);
}

TEST_CASE("moved-from Task is empty and does not double-free") {
    Task a = throwing_task();
    Task b = std::move(a);
    CHECK_FALSE(static_cast<bool>(a));
    CHECK(static_cast<bool>(b));
    b.resume();
    CHECK(b.done());
}
