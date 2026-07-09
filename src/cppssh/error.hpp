#pragma once

#include <stdexcept>
#include <string>

namespace cppssh {

class ssh_error : public std::runtime_error {
   public:
    using std::runtime_error::runtime_error;
    explicit ssh_error(const std::string& msg) : std::runtime_error(msg) {}
};

}  // namespace cppssh
