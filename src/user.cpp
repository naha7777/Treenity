#include "user.hpp"

#include <cstdint>
#include <string>

User::User(const    std::string&    id,
           const    std::string&    topic_name,
           const    std::string&    ipc_path,
           const    std::string&    prefix,
           std::int32_t             offset)
    : id(id),
      topic_name(topic_name),
      offset(offset),
      prefix(prefix),
      ipc_path(ipc_path),
      connected(true) {}

void    User::disconnect() {
    connected = false;
}