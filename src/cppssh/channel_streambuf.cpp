#include "cppssh/channel_streambuf.hpp"

#include "cppssh/connection.hpp"

namespace cppssh {

std::streambuf::int_type ChannelInBuf::underflow() {
    // if we still buffered chars, just return the current one
    if (gptr() < egptr()) return traits_type::to_int_type(*gptr());

    size_t n = conn_.read_in(buf_.data(), buf_.size());

    if (n == 0) return traits_type::eof();

    // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    setg(buf_.data(), buf_.data(), buf_.data() + n);

    return traits_type::to_int_type(*gptr());
}

std::streambuf::int_type ChannelOutBuf::overflow(int_type ch) {
    if (ch == traits_type::eof()) return ch;
    char c = static_cast<char>(ch);
    conn_.write_out(&c, 1, is_stderr_);

    return ch;
}

std::streamsize ChannelOutBuf::xsputn(const char* s, std::streamsize n) {
    conn_.write_out(s, static_cast<size_t>(n), is_stderr_);
    return n;
}

}  // namespace cppssh
