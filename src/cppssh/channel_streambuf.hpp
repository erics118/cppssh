#pragma once

#include <libssh/libssh.h>

#include <array>
#include <streambuf>

namespace cppssh {

// input streambuf
// blocking reads from ssh_channel stdout (client stdin)
class ChannelInBuf : public std::streambuf {
   public:
    explicit ChannelInBuf(ssh_channel chan) : chan_(chan) {}

   protected:
    int_type underflow() override;

   private:
    ssh_channel chan_;
    std::array<char, 4096> buf_{};
};

// output streambuf
// writes to ssh_channel (client stdout or stderr) depending on is_stderr
class ChannelOutBuf : public std::streambuf {
   public:
    ChannelOutBuf(ssh_channel chan, bool is_stderr)
        : chan_(chan), is_stderr_(is_stderr) {}

   protected:
    int_type overflow(int_type ch) override;
    std::streamsize xsputn(const char* s, std::streamsize n) override;

   private:
    ssh_channel chan_;
    bool is_stderr_;
};

}  // namespace cppssh
