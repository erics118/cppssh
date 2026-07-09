#include "cppssh/session.hpp"

#include <libssh/server.h>

namespace cppssh {

Session::Session(
    ssh_channel channel, std::string command, std::optional<PublicKey> key)
    : channel_(channel),
      command_(std::move(command)),
      key_(std::move(key)),
      in_buf_(channel),
      out_buf_(channel, false),
      err_buf_(channel, true),
      in_(&in_buf_),
      out_(&out_buf_),
      err_(&err_buf_) {}

void Session::exit(int code) {
    if (exited_) return;
    exited_ = true;
    out_.flush();
    err_.flush();
    ssh_channel_request_send_exit_status(channel_, code);
    ssh_channel_send_eof(channel_);
    ssh_channel_close(channel_);
}

}  // namespace cppssh
