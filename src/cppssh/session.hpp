#pragma once

#include <libssh/libssh.h>

#include <format>
#include <istream>
#include <optional>
#include <ostream>
#include <print>
#include <string>
#include <string_view>

#include "cppssh/channel_streambuf.hpp"
#include "cppssh/public_key.hpp"

namespace cppssh {

// an authenticated exec session
// constructed by server, passed by reference to the user handler
class Session {
   public:
    Session(
        ssh_channel channel, std::string command, std::optional<PublicKey> key);

    std::string_view command() const { return command_; }
    std::optional<PublicKey> public_key() const { return key_; }
    void exit(int code);

    std::istream& in() { return in_; }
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
    ssh_channel channel_;
    std::string command_;
    std::optional<PublicKey> key_;
    bool exited_ = false;

    ChannelInBuf in_buf_;
    ChannelOutBuf out_buf_;
    ChannelOutBuf err_buf_;
    std::istream in_;
    std::ostream out_;
    std::ostream err_;
};

}  // namespace cppssh
