#include "cppssh/session.hpp"

#include "cppssh/connection.hpp"

namespace cppssh {

Session::Session(
    Connection& conn, std::string command, std::optional<PublicKey> key)
    : conn_(conn),
      command_(std::move(command)),
      key_(key),
      in_buf_(conn),
      out_buf_(conn, false),
      err_buf_(conn, true),
      in_(&in_buf_),
      out_(&out_buf_),
      err_(&err_buf_) {}

// hand the handler the connection's disconnect signal
std::stop_token Session::stop_token() const { return conn_.stop_token(); }

void Session::exit(int code) {
    if (exited_) return;
    exited_ = true;

    // flush the buffers before handling exit procedure
    out_.flush();
    err_.flush();

    // record exit code and wake the pump up to send it
    conn_.finish(code);
}

}  // namespace cppssh
