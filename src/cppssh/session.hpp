#pragma once

#include <format>
#include <optional>
#include <ostream>
#include <print>
#include <stop_token>
#include <string>
#include <string_view>
#include <utility>

#include "cppssh/channel_streambuf.hpp"
#include "cppssh/connection.hpp"
#include "cppssh/public_key.hpp"

namespace cppssh {

// an authenticated exec session
// constructed by server, passed by reference to the user handler
class Session {
   public:
    Session(Connection& conn, std::string command, std::optional<PublicKey> key);

    std::string_view command() const { return command_; }
    std::optional<PublicKey> public_key() const { return key_; }

    // requested-stop when the client disconnects (e.g. for a parked handler)
    std::stop_token stop_token() const;

    // co_await the next stdin chunk, empty str means eof
    ReadAwaitable read() { return ReadAwaitable{conn_}; }

    Waker waker() { return Waker{conn_}; }

    // write raw bytes to stdout, as it's faster than out() for bulk payloads
    // and std::move()s the buffer when possible
    void write(std::string data) { conn_.queue_out(std::move(data)); }

    void exit(int code);

    std::ostream& out() { return out_; }
    std::ostream& err() { return err_; }

    // std::print-style wrappers
    template <class... Args>
    void print(std::format_string<Args...> fmt, Args&&... args) {
        std::print(out_, fmt, std::forward<Args>(args)...);
    }
    template <class... Args>
    void println(std::format_string<Args...> fmt, Args&&... args) {
        std::println(out_, fmt, std::forward<Args>(args)...);
    }
    void println() { std::println(out_); }

    template <class... Args>
    void eprint(std::format_string<Args...> fmt, Args&&... args) {
        std::print(err_, fmt, std::forward<Args>(args)...);
    }
    template <class... Args>
    void eprintln(std::format_string<Args...> fmt, Args&&... args) {
        std::println(err_, fmt, std::forward<Args>(args)...);
    }
    void eprintln() { std::println(err_); }

   private:
    Connection& conn_;
    std::string command_;
    std::optional<PublicKey> key_;
    bool exited_ = false;

    ChannelOutBuf out_buf_;
    ChannelOutBuf err_buf_;
    std::ostream out_;
    std::ostream err_;
};

}  // namespace cppssh
