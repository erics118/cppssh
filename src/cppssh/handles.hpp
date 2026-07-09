#pragma once

#include <libssh/libssh.h>
#include <libssh/server.h>
#include <unistd.h>

#include <utility>

namespace cppssh {

class FdHandle {
   public:
    FdHandle() = default;
    explicit FdHandle(int fd) : fd_(fd) {}
    ~FdHandle() { reset(); }

    FdHandle(const FdHandle&) = delete;
    FdHandle& operator=(const FdHandle&) = delete;

    FdHandle(FdHandle&& other) noexcept : fd_(std::exchange(other.fd_, -1)) {}
    FdHandle& operator=(FdHandle&& other) noexcept {
        if (this != &other) {
            reset();
            fd_ = std::exchange(other.fd_, -1);
        }
        return *this;
    }

    [[nodiscard]] int get() const { return fd_; }
    explicit operator bool() const { return fd_ >= 0; }

    int release() { return std::exchange(fd_, -1); }
    void reset(int fd = -1) {
        if (fd_ >= 0) ::close(fd_);
        fd_ = fd;
    }

   private:
    int fd_ = -1;
};

class BindHandle {
   public:
    BindHandle() = default;
    explicit BindHandle(ssh_bind bind) : bind_(bind) {}
    ~BindHandle() { reset(); }

    BindHandle(const BindHandle&) = delete;
    BindHandle& operator=(const BindHandle&) = delete;

    BindHandle(BindHandle&& other) noexcept
        : bind_(std::exchange(other.bind_, nullptr)) {}
    BindHandle& operator=(BindHandle&& other) noexcept {
        if (this != &other) {
            reset();
            bind_ = std::exchange(other.bind_, nullptr);
        }
        return *this;
    }

    [[nodiscard]] ssh_bind get() const { return bind_; }
    explicit operator bool() const { return bind_ != nullptr; }

    ssh_bind release() { return std::exchange(bind_, nullptr); }
    void reset(ssh_bind bind = nullptr) {
        if (bind_ != nullptr) ssh_bind_free(bind_);
        bind_ = bind;
    }

   private:
    ssh_bind bind_ = nullptr;
};

class SessionHandle {
   public:
    SessionHandle() = default;
    explicit SessionHandle(ssh_session session) : session_(session) {}
    ~SessionHandle() { reset(); }

    SessionHandle(const SessionHandle&) = delete;
    SessionHandle& operator=(const SessionHandle&) = delete;

    SessionHandle(SessionHandle&& other) noexcept
        : session_(std::exchange(other.session_, nullptr)) {}
    SessionHandle& operator=(SessionHandle&& other) noexcept {
        if (this != &other) {
            reset();
            session_ = std::exchange(other.session_, nullptr);
        }
        return *this;
    }

    [[nodiscard]] ssh_session get() const { return session_; }
    explicit operator bool() const { return session_ != nullptr; }

    ssh_session release() { return std::exchange(session_, nullptr); }
    void reset(ssh_session session = nullptr) {
        if (session_ != nullptr) {
            ssh_disconnect(session_);
            ssh_free(session_);
        }
        session_ = session;
    }

   private:
    ssh_session session_ = nullptr;
};

class ChannelHandle {
   public:
    ChannelHandle() = default;
    explicit ChannelHandle(ssh_channel channel) : channel_(channel) {}
    ~ChannelHandle() { reset(); }

    ChannelHandle(const ChannelHandle&) = delete;
    ChannelHandle& operator=(const ChannelHandle&) = delete;

    ChannelHandle(ChannelHandle&& other) noexcept
        : channel_(std::exchange(other.channel_, nullptr)) {}
    ChannelHandle& operator=(ChannelHandle&& other) noexcept {
        if (this != &other) {
            reset();
            channel_ = std::exchange(other.channel_, nullptr);
        }
        return *this;
    }

    [[nodiscard]] ssh_channel get() const { return channel_; }
    explicit operator bool() const { return channel_ != nullptr; }

    ssh_channel release() { return std::exchange(channel_, nullptr); }
    void reset(ssh_channel channel = nullptr) {
        if (channel_ != nullptr) ssh_channel_free(channel_);
        channel_ = channel;
    }

   private:
    ssh_channel channel_ = nullptr;
};

class KeyHandle {
   public:
    KeyHandle() = default;
    explicit KeyHandle(ssh_key key) : key_(key) {}
    ~KeyHandle() { reset(); }

    KeyHandle(const KeyHandle&) = delete;
    KeyHandle& operator=(const KeyHandle&) = delete;

    KeyHandle(KeyHandle&& other) noexcept
        : key_(std::exchange(other.key_, nullptr)) {}
    KeyHandle& operator=(KeyHandle&& other) noexcept {
        if (this != &other) {
            reset();
            key_ = std::exchange(other.key_, nullptr);
        }
        return *this;
    }

    [[nodiscard]] ssh_key get() const { return key_; }
    explicit operator bool() const { return key_ != nullptr; }

    ssh_key release() { return std::exchange(key_, nullptr); }
    void reset(ssh_key key = nullptr) {
        if (key_ != nullptr) ssh_key_free(key_);
        key_ = key;
    }

   private:
    ssh_key key_ = nullptr;
};

class MessageHandle {
   public:
    MessageHandle() = default;
    explicit MessageHandle(ssh_message message) : message_(message) {}
    ~MessageHandle() { reset(); }

    MessageHandle(const MessageHandle&) = delete;
    MessageHandle& operator=(const MessageHandle&) = delete;

    MessageHandle(MessageHandle&& other) noexcept
        : message_(std::exchange(other.message_, nullptr)) {}
    MessageHandle& operator=(MessageHandle&& other) noexcept {
        if (this != &other) {
            reset();
            message_ = std::exchange(other.message_, nullptr);
        }
        return *this;
    }

    [[nodiscard]] ssh_message get() const { return message_; }
    explicit operator bool() const { return message_ != nullptr; }

    ssh_message release() { return std::exchange(message_, nullptr); }
    void reset(ssh_message message = nullptr) {
        if (message_ != nullptr) ssh_message_free(message_);
        message_ = message;
    }

   private:
    ssh_message message_ = nullptr;
};

}  // namespace cppssh
