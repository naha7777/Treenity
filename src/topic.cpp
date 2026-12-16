#include "topic.hpp"
#include "hashmap.hpp"
#include "subscriber.hpp"
#include <mqueue.h>
#include <stdexcept>
#include <cstring>

Topic::Topic(std::string name, Hashmap* clients)
    :   name(std::move(name)),
        clients_map(clients),
        worker(&Topic::processLoop, this) {}

Topic::~Topic() {
    stop_requested.store(true);
    cv.notify_all();
    if (worker.joinable()) {
        worker.join();
    }
}

void Topic::enqueueMessage(std::string msg) {
    {
        std::lock_guard<std::mutex> lock(mtx);
        pending_msgs.push(std::move(msg));
    }
    cv.notify_one();
}

void Topic::processLoop() {
    while (true) {
        std::string msg;
        std::int32_t msg_offset = 0;

        {
            std::unique_lock<std::mutex> lock(mtx);
            cv.wait(lock, [this]() {
                return stop_requested.load() || !pending_msgs.empty();
            });

            if (stop_requested.load() && pending_msgs.empty()) {
                break;
            }

            msg = std::move(pending_msgs.front());
            pending_msgs.pop();

            msg_offset = static_cast<std::int32_t>(content.size());
            content.push_back(msg);
        }

        deliverToMatchingConsumers(msg_offset, msg);
    }
}

void Topic::deliverToMatchingConsumers(std::int32_t msg_offset, const std::string& msg) {
    if (clients_map == nullptr) {
        return;
    }

    std::size_t sep = msg.find(':');
    std::string key = (sep != std::string::npos) ? msg.substr(0, sep) : msg;

    std::vector<std::string> matched_ids;
    {
        std::lock_guard<std::mutex> lock(mtx);
        matched_ids = consumers.match(key);
    }

    for (const std::string& sub_id : matched_ids) {
        Subscriber* sub = clients_map->find(sub_id);
        if (sub == nullptr || !sub->isConnected()) {
            continue;
        }
        if (sub->getTopicName() != name) {
            continue;
        }
        if (msg_offset < sub->getOffset()) {
            continue;
        }

        const std::string& ipc = sub->getIpcPath();
        if (!ipc.empty()) {
            // Same wire format as the backlog of handleSubscribe: "<offset>:<key>:<body>"
            // (the client reads the offset before the first ':')
            std::string wire = std::to_string(msg_offset) + ":" + msg;
            mqd_t sub_mq = mq_open(ipc.c_str(), O_WRONLY);
            if (sub_mq != (mqd_t)-1) {
                mq_send(sub_mq, wire.c_str(), wire.size() + 1, 0);
                mq_close(sub_mq);
            }
        }
    }
}

void Topic::addMessage(std::string msg) {
    std::lock_guard<std::mutex> lock(mtx);
    content.push_back(std::move(msg));
}

std::string Topic::getMsg(int i) {
    std::lock_guard<std::mutex> lock(mtx);
    if (i < 0 || static_cast<std::size_t>(i) >= content.size()) {
        throw std::out_of_range("Topic::getMsg index out of range");
    }
    return content[static_cast<std::size_t>(i)];
}

std::string Topic::getName() {
    std::lock_guard<std::mutex> lock(mtx);
    return name;
}

bool Topic::subscribe(const std::string& prefix, const std::string& consumer) {
    std::lock_guard<std::mutex> lock(mtx);
    return consumers.insert(prefix, consumer);
}

bool Topic::unsubscribe(const std::string& prefix, const std::string& consumer) {
    std::lock_guard<std::mutex> lock(mtx);
    return consumers.remove(prefix, consumer);
}

std::vector<std::string> Topic::consumersFor(const std::string& key) {
    std::lock_guard<std::mutex> lock(mtx);
    return consumers.match(key);
}

std::vector<std::pair<std::int32_t, std::string>> Topic::messagesFrom(std::int32_t start_offset) {
    std::lock_guard<std::mutex> lock(mtx);
    std::vector<std::pair<std::int32_t, std::string>> result;
    if (start_offset < 0) {
        start_offset = 0;
    }
    std::size_t idx = static_cast<std::size_t>(start_offset);
    for (; idx < content.size(); ++idx) {
        result.emplace_back(static_cast<std::int32_t>(idx), content[idx]);
    }
    return result;
}