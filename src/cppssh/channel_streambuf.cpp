#include "cppssh/channel_streambuf.hpp"

#include <cstdint>

namespace cppssh {

std::streambuf::int_type ChannelInBuf::underflow() {
    if (gptr() < egptr()) return traits_type::to_int_type(*gptr());

    int n = ssh_channel_read(
        chan_, buf_.data(), static_cast<uint32_t>(buf_.size()), 0);

    // EOF or error
    if (n <= 0) return traits_type::eof();
    // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    setg(buf_.data(), buf_.data(), buf_.data() + n);

    return traits_type::to_int_type(*gptr());
}

std::streambuf::int_type ChannelOutBuf::overflow(int_type ch) {
    if (ch == traits_type::eof()) return ch;
    char c = static_cast<char>(ch);
    int rc = is_stderr_ ? ssh_channel_write_stderr(chan_, &c, 1)
                        : ssh_channel_write(chan_, &c, 1);

    return rc == 1 ? ch : traits_type::eof();
}

std::streamsize ChannelOutBuf::xsputn(const char* s, std::streamsize n) {
    int rc = is_stderr_
               ? ssh_channel_write_stderr(chan_, s, static_cast<uint32_t>(n))
               : ssh_channel_write(chan_, s, static_cast<uint32_t>(n));

    return rc < 0 ? 0 : rc;
}

}  // namespace cppssh
