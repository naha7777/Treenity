/*
    /===========================================\
    |				   Include				    |
    \===========================================/
*/

#include <cstdint>
#include <string>
#include "json.hpp"
#include "subscriber.hpp"

/*
    /===========================================\
    |				  Function				    |
    \===========================================/
*/

using json = nlohmann::ordered_json;

Subscriber::Subscriber(const    std::string&    id,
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

void    Subscriber::disconnect() {
    connected = false;
}

void Subscriber::reconnect(const std::string& new_topic,
                     const std::string& new_ipc,
                     const std::string& new_prefix,
                     bool               has_custom_offset,
                     std::int32_t       custom_offset) {
    if (has_custom_offset){
        offset = custom_offset;
    } else if (new_topic != topic_name) {
        offset = 0;
    }

    topic_name = new_topic;
    ipc_path = new_ipc;
    prefix = new_prefix;
    connected = true;
}

void Subscriber::commitOffset(std::int32_t next_offset) {
    offset = next_offset;
}

const std::string&  Subscriber::getId() const {
    return id;
}

const std::string&  Subscriber::getTopicName() const {
    return topic_name;
}

std::int32_t    Subscriber::getOffset() const {
    return offset;
}

const std::string&  Subscriber::getPrefix() const {
    return prefix;
}

const std::string&  Subscriber::getIpcPath() const {
    return ipc_path;
}

bool Subscriber::isConnected() const {
    return connected;
}

std::string Subscriber::toJson() const {
    json j;
    j["client"] = id;
    j["topic"] = topic_name;
    j["offset"] = offset;
    j["prefix"] = prefix;
    j["ipc"] = ipc_path;
    return j.dump(-1, ' ', false, json::error_handler_t::replace);
}
