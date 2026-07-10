#include "cppssh/connection.hpp"

#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <string_view>

#include "cppssh/error.hpp"

namespace cppssh {

namespace {

// send stdin bytes to the connection's inbound buffer
// returns the number of bytes consumed
int cb_data(ssh_session /*s*/, ssh_channel /*c*/, void* data, uint32_t len,
    int is_stderr, void* u) {
    if (is_stderr != 0) {  // clients don't send stderr
        return static_cast<int>(len);
    }

    auto* connection = static_cast<Connection*>(u);
    connection->feed_in(static_cast<char*>(data), len);

    return static_cast<int>(len);
}

// client is done sending, so we mark an eof
void cb_eof(ssh_session /*s*/, ssh_channel /*c*/, void* u) {
    auto* connection = static_cast<Connection*>(u);
    connection->mark_input_eof();
}

// client closed the channel, so we actually mark a hangup
void cb_close(ssh_session /*s*/, ssh_channel /*c*/, void* u) {
    auto* connection = static_cast<Connection*>(u);
    connection->mark_hangup();
}

// self-pipe woke the pump. all we need to do is drain the pipe so dopoll
// doesn't spin
int cb_wake(socket_t fd, int /*revents*/, void* /*u*/) {
    std::array<char, 64> b{};
    while (::read(fd, b.data(), sizeof(b)) > 0) {
        // empty
    }
    return 0;
}

// set a file descriptor to non-blocking mode, throwing on error
void set_nonblocking(int fd) {
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg)
    int flags = ::fcntl(fd, F_GETFL, 0);
    if (flags == -1) throw ssh_error("fcntl(F_GETFL) failed");

    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg)
    if (::fcntl(fd, F_SETFL, flags | O_NONBLOCK) == -1) {
        throw ssh_error("fcntl(F_SETFL) failed");
    }
}

// write all bytes in data to the channel, returning false on error
bool write_all(ssh_channel channel, std::string_view data, bool is_stderr) {
    while (!data.empty()) {
        uint32_t chunk = static_cast<uint32_t>(
            std::min<size_t>(data.size(), std::numeric_limits<int>::max()));
        std::string_view current = data.substr(0, chunk);

        int n = is_stderr
                  ? ssh_channel_write_stderr(channel, current.data(), chunk)
                  : ssh_channel_write(channel, current.data(), chunk);
        if (n <= 0) return false;

        data.remove_prefix(static_cast<size_t>(n));
    }
    return true;
}

}  // namespace

Connection::Connection(SessionHandle session, ChannelHandle channel)
    : session_(std::move(session)), channel_(std::move(channel)) {
    // the pipe is only used as a wakeup signal. we don't care about the data
    std::array<int, 2> fds{};
    if (::pipe(fds.data()) != 0) throw ssh_error("pipe() failed");

    // so neither draining nor sending a wake byte can block
    set_nonblocking(fds[0]);
    set_nonblocking(fds[1]);

    wake_r_.reset(fds[0]);
    wake_w_.reset(fds[1]);

    // register channel callbacks now, before the exec request is read, so stdin
    // is captured instead of being buffered and dropped
    ccb_.size = sizeof(ccb_);
    ccb_.userdata = this;
    ccb_.channel_data_function = cb_data;
    ccb_.channel_eof_function = cb_eof;
    ccb_.channel_close_function = cb_close;
    ssh_set_channel_callbacks(channel_.get(), &ccb_);
}

Connection::~Connection() {
    // free event_ in case it never ran or threw before cleanup
    if (event_ != nullptr) ssh_event_free(event_);
}

// wake the pump thread
void Connection::wake() {
    char b = 'x';
    ssize_t rc = ::write(wake_w_.get(), &b, 1);

    // we don't care if pipe is full, it will get drained anyway
    (void)rc;
}

// pump thread:

void Connection::feed_in(const char* data, size_t len) {
    // queue bytes from the client into the inbound buffer
    {
        std::lock_guard lk(in_mutex_);
        in_buf_.append(data, len);
    }
    // wake the unique handler if it was blocked waiting for input
    in_cv_.notify_one();
}

void Connection::mark_input_eof() {
    // mark inbound buffer as eof
    {
        std::lock_guard lk(in_mutex_);
        in_eof_ = true;
    }
    // notify all (currently one) handlers waiting for input
    in_cv_.notify_all();
    // no stop bc the client is still connected and reading the output
}

void Connection::mark_hangup() {
    {
        std::lock_guard lk(in_mutex_);
        in_eof_ = true;
        // any in-progress read returns eof
    }
    // fire stop token so handler can exit
    stop_.request_stop();
    // notify handlers waiting for input so they can see the stop token and exit
    in_cv_.notify_all();
}

// handler side:

// blocking read of up to n bytes in in_buf_
// sleeps until we have bytes or hit eof
size_t Connection::read_in(char* dst, size_t n) {
    std::unique_lock lk(in_mutex_);

    // wait until we have bytes or hit eof
    in_cv_.wait(lk, [&] { return !in_buf_.empty() || in_eof_; });

    // buf is empty, we hit eof, so return 0 to signal the stream is done
    if (in_buf_.empty()) return 0;

    size_t take = std::min(n, in_buf_.size());
    std::memcpy(dst, in_buf_.data(), take);
    in_buf_.erase(0, take);

    // return the number of bytes we actually read
    return take;
}

// write to the pending error or output buffer
void Connection::write_out(const char* data, size_t n, bool is_stderr) {
    // append to the pending buffer under a mutex
    {
        std::lock_guard lk(out_mutex_);
        (is_stderr ? err_pending_ : out_pending_).append(data, n);
    }
    // wake the pump so it can drain the buffer to the client
    wake();
}

// store exit code, then send wakeup to pump thread so it can send the exit code
// to the client and close the channel
void Connection::finish(int code) {
    exit_code_ = code;
    done_.store(true);
    wake();
}

// on pump thread, move queued output to the client
// swap buffers under mutex, then write to channel outside mutex
bool Connection::drain_out() {
    // swap buffers under mutex
    std::string out;
    std::string err;
    {
        std::lock_guard lk(out_mutex_);
        out.swap(out_pending_);
        err.swap(err_pending_);
    }
    // write to the channels outside the mutex
    if (!out.empty() && !write_all(channel_.get(), out, false)) return false;
    if (!err.empty() && !write_all(channel_.get(), err, true)) return false;
    return true;
}

void Connection::pump() {
    // add the session and wake fd to poll set
    event_ = ssh_event_new();
    ssh_event_add_session(event_, session_.get());
    ssh_event_add_fd(event_, wake_r_.get(), POLLIN, cb_wake, this);

    for (;;) {
        // send anything the handler queued since last time
        if (!drain_out()) {
            mark_hangup();
            break;
        }

        if (done_.load()) {
            // drain any remaining output before sending exit code and closing
            // channel
            if (!drain_out()) {
                mark_hangup();
                break;
            }
            ssh_channel_request_send_exit_status(channel_.get(), exit_code_);
            ssh_channel_send_eof(channel_.get());
            ssh_channel_close(channel_.get());
            break;
        }

        // block until something happens, ie the client sends data, closes the
        // channel, or we have output to send
        int rc = ssh_event_dopoll(event_, -1);
        if (rc == SSH_ERROR || ssh_channel_is_open(channel_.get()) == 0) {
            // failed to poll or the channel is closed, so we need to exit
            mark_hangup();
            break;
        }
    }

    // manual cleanup of poll set
    ssh_event_remove_fd(event_, wake_r_.get());
    ssh_event_free(event_);
    event_ = nullptr;
}

}  // namespace cppssh
