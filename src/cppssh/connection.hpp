#pragma once

#include <libssh/callbacks.h>
#include <libssh/libssh.h>

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <mutex>
#include <stop_token>
#include <string>

#include "cppssh/handles.hpp"

namespace cppssh {

// per-connection state split between the pump and handler threads
// pump thread owns libssh session/channel and runs the event loop
// handler thread reads/writes through buffers without touching libssh
class Connection {
   public:
    Connection(SessionHandle session, ChannelHandle channel);
    ~Connection();

    Connection(const Connection&) = delete;
    Connection& operator=(const Connection&) = delete;
    Connection(Connection&&) = delete;
    Connection& operator=(Connection&&) = delete;

    ssh_session session() const { return session_.get(); }

    // pump loop
    // runs on the calling thread until the handler finishes or the client
    // disconnects
    void pump();

    // handler side:

    // blocking read of up to n bytes into dst; returns bytes read, 0 at eof
    size_t read_in(char* dst, size_t n);

    // queue bytes for the client's stdout/stderr and wake the pump
    void write_out(const char* data, size_t n, bool is_stderr);

    // mark the handler finished with an exit code and wake the pump
    void finish(int code);

    // requested-stop when the client disconnects
    std::stop_token stop_token() const { return stop_.get_token(); }

    // pump side:

    // incoming client stdin
    void feed_in(const char* data, size_t len);

    // client half-closed stdin
    void mark_input_eof();

    // client gone
    void mark_hangup();

   private:
    bool drain_out();
    void wake();

    SessionHandle session_;
    ChannelHandle channel_;
    ssh_event event_ = nullptr;
    ssh_channel_callbacks_struct ccb_{};
    FdHandle wake_r_, wake_w_;

    std::mutex in_mutex_;
    std::condition_variable in_cv_;
    std::string in_buf_;
    bool in_eof_{};

    std::mutex out_mutex_;
    std::string out_pending_, err_pending_;

    std::atomic<bool> done_{false};
    int exit_code_ = 0;

    std::stop_source stop_;
};

}  // namespace cppssh
