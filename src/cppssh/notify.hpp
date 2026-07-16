#pragma once

#include <coroutine>
#include <optional>
#include <utility>

#include "cppssh/connection.hpp"
#include "cppssh/session.hpp"

namespace cppssh {

// single-shot, same-loop wait/wake point between two handler coroutines
// not thread-safe: both wait() and fire() run on the event loop thread
// T must be default-constructible; a default-constructed result from
template <class T>
class Notify {
   public:
    class Awaitable {
       public:
        Awaitable(Notify& notify, Waker waker) : notify_(&notify), waker_(waker) {}
        ~Awaitable() {
            if (parked_) notify_->waiter_ = nullptr;
        }

        Awaitable(const Awaitable&) = delete;
        Awaitable& operator=(const Awaitable&) = delete;
        Awaitable(Awaitable&&) = delete;
        Awaitable& operator=(Awaitable&&) = delete;

        bool await_ready() {
            if (notify_->pending_.has_value()) {
                value_ = std::move(notify_->pending_);
                notify_->pending_.reset();
                return true;
            }
            return false;
        }
        void await_suspend(std::coroutine_handle<> h) {
            waker_.park(h);
            notify_->waiter_ = this;
            parked_ = true;
        }
        T await_resume() {
            if (value_.has_value()) return std::move(*value_);
            return T{};
        }

       private:
        friend class Notify;
        Notify* notify_;
        Waker waker_;
        std::optional<T> value_;
        bool parked_ = false;
    };

    Notify() = default;
    ~Notify() {
        // if a waiter is still parked, detach it so its resume doesn't touch Notify
        if (waiter_ != nullptr) {
            waiter_->parked_ = false;
            waiter_->waker_.wake();
            waiter_ = nullptr;
        }
    }

    Notify(const Notify&) = delete;
    Notify& operator=(const Notify&) = delete;
    Notify(Notify&&) = delete;
    Notify& operator=(Notify&&) = delete;

    Awaitable wait(Session& s) { return Awaitable{*this, s.waker()}; }

    // wake the parked waiter with value, or buffer it for a future wait()
    void fire(T value) {
        if (waiter_ != nullptr) {
            waiter_->value_ = std::move(value);
            waiter_->parked_ = false;  // detach: its resume won't touch us
            waiter_->waker_.wake();
            waiter_ = nullptr;
        } else {
            pending_ = std::move(value);
        }
    }

    [[nodiscard]] bool has_waiter() const { return waiter_ != nullptr; }

   private:
    Awaitable* waiter_ = nullptr;
    std::optional<T> pending_;
};

}  // namespace cppssh
