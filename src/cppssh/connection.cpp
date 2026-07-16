#include "cppssh/connection.hpp"

#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

#include <algorithm>
#include <cstring>
#include <limits>
#include <string_view>

namespace cppssh {

namespace {

// send stdin bytes to the connection's inbound buffer
// returns the number of bytes consumed
int cb_data(ssh_session /*s*/, ssh_channel /*c*/, void* data, uint32_t len, int is_stderr,
            void* u) {
    if (is_stderr != 0) {  // clients don't send stderr
        return static_cast<int>(len);
    }

    auto* connection = static_cast<Connection*>(u);
    connection->on_data(static_cast<char*>(data), len);

    return static_cast<int>(len);
}

// client is done sending, so we mark an eof
void cb_eof(ssh_session /*s*/, ssh_channel /*c*/, void* u) {
    auto* connection = static_cast<Connection*>(u);
    connection->on_eof();
}

// client closed the channel, so we actually mark a hangup
void cb_close(ssh_session /*s*/, ssh_channel /*c*/, void* u) {
    auto* connection = static_cast<Connection*>(u);
    connection->on_close();
}

// write all bytes in data to the channel, returning false on error
bool write_all(ssh_channel channel, std::string_view data, bool is_stderr) {
    while (!data.empty()) {
        uint32_t chunk =
            static_cast<uint32_t>(std::min<size_t>(data.size(), std::numeric_limits<int>::max()));
        std::string_view current = data.substr(0, chunk);

        int n = is_stderr ? ssh_channel_write_stderr(channel, current.data(), chunk)
                          : ssh_channel_write(channel, current.data(), chunk);
        if (n <= 0) return false;

        data.remove_prefix(static_cast<size_t>(n));
    }
    return true;
}

}  // namespace

Connection::Connection(SessionHandle session, ChannelHandle channel)
    : session_(std::move(session)), channel_(std::move(channel)) {
    // register channel callbacks now, before the exec request is read, so stdin
    // is captured instead of being buffered and dropped
    ccb_.size = sizeof(ccb_);
    ccb_.userdata = this;
    ccb_.channel_data_function = cb_data;
    ccb_.channel_eof_function = cb_eof;
    ccb_.channel_close_function = cb_close;
    ssh_set_channel_callbacks(channel_.get(), &ccb_);
}

void Connection::on_data(const char* data, size_t len) { in_buf_.append(data, len); }

void Connection::on_eof() { in_eof_ = true; }

void Connection::on_close() { mark_hangup(); }

void Connection::mark_hangup() {
    in_eof_ = true;          // resumes a reader-parked handler with eof
    wake_requested_ = true;  // resumes a Notify-parked handler with a cancel
    // fire stop token so handler can exit
    stop_.request_stop();
}

std::string Connection::take_input() {
    if (in_buf_.empty()) return {};
    return std::exchange(in_buf_, {});
}

// write to the pending error or output buffer
void Connection::write_out(const char* data, size_t n, bool is_stderr) {
    // append to the pending buffer
    (is_stderr ? err_pending_ : out_pending_).append(data, n);
}

// store exit code, then send wakeup to pump thread so it can send the exit code
// to the client and close the channel
void Connection::finish(int code) {
    exit_code_ = code;
    finished_ = true;
}

// move queued output to the client
bool Connection::drain_out() {
    if (!out_pending_.empty()) {
        if (!write_all(channel_.get(), out_pending_, false)) return false;
        out_pending_.clear();
    }
    if (!err_pending_.empty()) {
        if (!write_all(channel_.get(), err_pending_, true)) return false;
        err_pending_.clear();
    }
    return true;
}

}  // namespace cppssh
