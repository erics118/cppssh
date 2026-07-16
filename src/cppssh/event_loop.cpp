#include "cppssh/event_loop.hpp"

#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

#include <array>
#include <cstdio>
#include <print>
#include <utility>

#include "cppssh/error.hpp"

namespace cppssh {

namespace {

// self-pipe woke the loop. all we need to do is is drain the pump so dopoll doesn't spin
int cb_wake(socket_t fd, int /*revents*/, void* /*u*/) {
    std::array<char, 64> b{};
    while (::read(fd, b.data(), sizeof(b)) > 0) {
        // empty
    }
    return 0;
}

// set a file descriptor to non-blocking mode, throwing on error
void set_nonblocking(int fd) {
    int flags = ::fcntl(fd, F_GETFL, 0);
    if (flags == -1) throw ssh_error("fcntl(F_GETFL) failed");

    if (::fcntl(fd, F_SETFL, flags | O_NONBLOCK) == -1) {
        throw ssh_error("fcntl(F_SETFL) failed");
    }
}

}  // namespace

EventLoop::EventLoop() {
    std::array<int, 2> fds{};
    if (::pipe(fds.data()) != 0) throw ssh_error("pipe() failed");
    set_nonblocking(fds[0]);
    set_nonblocking(fds[1]);
    wake_r_.reset(fds[0]);
    wake_w_.reset(fds[1]);
}

EventLoop::~EventLoop() { stop(); }

void EventLoop::start() {
    if (thread_.joinable()) return;
    thread_ = std::jthread([this](std::stop_token token) { run(token); });
}

void EventLoop::stop() {
    if (!thread_.joinable()) return;
    thread_.request_stop();
    wake();
    thread_.join();
}

void EventLoop::wake() {
    char b = 'x';
    ssize_t rc = ::write(wake_w_.get(), &b, 1);
    (void)rc;  // pipe full is fine; it will be drained
}

void EventLoop::register_entry(std::unique_ptr<LoopEntry> entry) {
    {
        std::lock_guard lk(reg_mutex_);
        incoming_.push_back(std::move(entry));
    }
    wake();
}

void EventLoop::drain_registrations() {
    std::vector<std::unique_ptr<LoopEntry>> batch;
    {
        std::lock_guard lk(reg_mutex_);
        batch.swap(incoming_);
    }
    for (auto& e : batch) {
        if (ssh_event_add_session(event_, e->conn.session()) != SSH_OK) {
            continue;  // drop; unique_ptr frees the session/channel
        }
        // start the handler: runs the body to its first suspension or return
        if (e->task) e->task.resume();
        active_.push_back(std::move(e));
    }
}

void EventLoop::finalize(LoopEntry& e) {
    if (e.task) {
        try {
            e.task.rethrow_if_error();
        } catch (const std::exception& ex) {
            std::println(stderr, "cppssh handler error: {}", ex.what());
        }
    }
    ssh_channel chan = e.conn.channel();
    if (ssh_channel_is_open(chan) != 0) {
        ssh_channel_request_send_exit_status(chan, e.conn.exit_code());
        ssh_channel_send_eof(chan);
        ssh_channel_close(chan);
    }
    ssh_event_remove_session(event_, e.conn.session());
}

void EventLoop::run(std::stop_token token) {
    event_ = ssh_event_new();
    ssh_event_add_fd(event_, wake_r_.get(), POLLIN, cb_wake, this);

    while (!token.stop_requested()) {
        drain_registrations();

        // resume any handler whose stdin is ready (bytes buffered or eof)
        for (auto& e : active_) {
            if (e->conn.has_parked_reader() && e->conn.input_ready()) {
                e->conn.take_reader().resume();
            }
        }

        for (auto& e : active_) {
            if (e->conn.has_parked_waiter() && e->conn.wake_requested()) {
                e->conn.take_waiter().resume();
            }
        }

        // flush queued output; a write failure means the client is gone
        for (auto& e : active_) {
            if (!e->conn.drain_out()) e->conn.mark_hangup();
        }

        // finalize completed connections (send exit status, close, unregister)
        std::erase_if(active_, [this](std::unique_ptr<LoopEntry>& e) {
            if (!e->task || e->task.done()) {
                finalize(*e);
                return true;
            }
            return false;
        });

        // block until stdin, a disconnect, a registration, or stop wakes us
        ssh_event_dopoll(event_, -1);
    }

    for (auto& e : active_) finalize(*e);
    active_.clear();
    ssh_event_remove_fd(event_, wake_r_.get());
    ssh_event_free(event_);
    event_ = nullptr;
}

}  // namespace cppssh
