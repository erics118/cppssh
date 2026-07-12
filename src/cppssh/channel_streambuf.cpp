#include "cppssh/channel_streambuf.hpp"

#include "cppssh/connection.hpp"

namespace cppssh {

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
