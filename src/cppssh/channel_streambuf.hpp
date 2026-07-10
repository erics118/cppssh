#pragma once

#include <array>
#include <streambuf>

namespace cppssh {

class Connection;

// input streambuf
// blocking reads of the client's stdin from the connection's inbound buffer
class ChannelInBuf : public std::streambuf {
   public:
    explicit ChannelInBuf(Connection& conn) : conn_(conn) {}

   protected:
    // read a single char from the connection's inbound buffer (stdin)
    int_type underflow() override;

   private:
    // NOLINTNEXTLINE(*-avoid-const-or-ref-data-members)
    Connection& conn_;
    std::array<char, 4096> buf_{};
};

// output streambuf
// queues bytes to the connection's outbound buffer (stdout or stderr)
class ChannelOutBuf : public std::streambuf {
   public:
    ChannelOutBuf(Connection& conn, bool is_stderr)
        : conn_(conn), is_stderr_(is_stderr) {}

   protected:
    // write a single char to the connection's outbound buffer (stdout or
    // stderr)
    int_type overflow(int_type ch) override;

    // bulk write to the connection's outbound buffer (stdout or stderr)
    std::streamsize xsputn(const char* s, std::streamsize n) override;

   private:
    // NOLINTNEXTLINE(*-avoid-const-or-ref-data-members)
    Connection& conn_;
    bool is_stderr_;
};

}  // namespace cppssh
