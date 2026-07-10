#pragma once

#include <stdexcept>

namespace cppssh {

class ssh_error : public std::runtime_error {
   public:
    using std::runtime_error::runtime_error;
};

}  // namespace cppssh
