#pragma once

#include <libssh/callbacks.h>
#include <libssh/libssh.h>

#include <coroutine>
#include <cstddef>
#include <stop_token>
#include <string>

#include "cppssh/handles.hpp"

namespace cppssh {

// per-connection state owned by the event loop and touched only by the event loop thread
class Connection {
   public:
    Connection(SessionHandle session, ChannelHandle channel);
    ~Connection() = default;

    Connection(const Connection&) = delete;
    Connection& operator=(const Connection&) = delete;
    Connection(Connection&&) = delete;
    Connection& operator=(Connection&&) = delete;

    [[nodiscard]] ssh_session session() const { return session_.get(); }
    [[nodiscard]] ssh_channel channel() const { return channel_.get(); }

    // handler side (run during coroutine reume on the event loop thread):

    // queue bytes for the client's stdout/stderr and wake the pump
    void write_out(const char* data, size_t n, bool is_stderr);

    // queue stdout bytes, moving the buffer in when nothing is pending yet
    // zero-copy fast path for relays, falls back to append otherwise
    void queue_out(std::string&& s) {
        if (out_pending_.empty()) {
            out_pending_ = std::move(s);
        } else {
            out_pending_.append(s);
        }
    }

    // mark the handler finished with an exit code and wake the pump
    void finish(int code);

    // requested-stop when the client disconnects
    [[nodiscard]] std::stop_token stop_token() const { return stop_.get_token(); }

    // input is ready when there are buffered bytes or we hit eof
    [[nodiscard]] bool input_ready() const { return !in_buf_.empty() || in_eof_; }

    // park the awaiting coroutine
    void park_reader(std::coroutine_handle<> h) { reader_ = h; }

    // take the next stdin chunk
    std::string take_input();

    // loop side:

    // channel callbacks
    void on_data(const char* data, size_t len);
    void on_eof();
    void on_close();

    [[nodiscard]] bool has_parked_reader() const { return reader_ != nullptr; }
    std::coroutine_handle<> take_reader() { return std::exchange(reader_, {}); }

    // waiter slot: a coroutine parked via a Notify (parallel to the reader
    // slot above). park_waiter clears any stale wake so a fresh park starts
    // unfired; the loop resumes when wake_requested() becomes true
    void park_waiter(std::coroutine_handle<> h) {
        waiter_ = h;
        wake_requested_ = false;
    }
    [[nodiscard]] bool has_parked_waiter() const { return waiter_ != nullptr; }
    std::coroutine_handle<> take_waiter() {
        wake_requested_ = false;
        return std::exchange(waiter_, {});
    }

    // a Notify fire() (value ready) or a client hangup (cancel) requests a wake
    void request_wake() { wake_requested_ = true; }
    [[nodiscard]] bool wake_requested() const { return wake_requested_; }

    // write queued output to channel, return false on write error
    bool drain_out();

    [[nodiscard]] bool finished() const { return finished_; }
    [[nodiscard]] int exit_code() const { return exit_code_; }

    // client gone
    void mark_hangup();

   private:
    SessionHandle session_;
    ChannelHandle channel_;
    ssh_channel_callbacks_struct ccb_{};

    std::string in_buf_;
    bool in_eof_{};

    std::string out_pending_;
    std::string err_pending_;

    bool finished_{};
    int exit_code_{};

    std::coroutine_handle<> reader_;
    std::coroutine_handle<> waiter_;
    bool wake_requested_ = false;
    std::stop_source stop_;
};

// returned by Session::read(), yielding the next stdin chunk
class ReadAwaitable {
   public:
    explicit ReadAwaitable(Connection& conn) : conn_(conn) {}

    [[nodiscard]] bool await_ready() const noexcept { return conn_.input_ready(); }
    void await_suspend(std::coroutine_handle<> h) noexcept { conn_.park_reader(h); }
    std::string await_resume() { return conn_.take_input(); }

   private:
    // NOLINTNEXTLINE(*-avoid-const-or-ref-data-members)
    Connection& conn_;
};

class Waker {
   public:
    explicit Waker(Connection& conn) : conn_(conn) {}

    void park(std::coroutine_handle<> h) { conn_.park_waiter(h); }
    void wake() { conn_.request_wake(); }

   private:
    // NOLINTNEXTLINE(*-avoid-const-or-ref-data-members)
    Connection& conn_;
};

}  // namespace cppssh
