#include "topic.hpp"
#include "hashmap.hpp"
#include "subscriber.hpp"
#include <mqueue.h>
#include <stdexcept>
#include <cstring>
#include <ctime>

Topic::Topic(std::string name, Hashmap* clients, std::mutex* cmtx)
    :   name(std::move(name)),
        clients_map(clients),
        clients_mtx(cmtx),
        worker(&Topic::processLoop, this) {}

Topic::~Topic() {
    stop_requested.store(true);
    cv.notify_all();
    if (worker.joinable()) {
        worker.join();
    }
}

void Topic::sendWire(const std::string& ipc, const std::string& wire) {
    if (ipc.empty()) return;
    mqd_t mq = mq_open(ipc.c_str(), O_WRONLY);
    if (mq == (mqd_t)-1) return;

    struct timespec ts{};
    clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_sec += 1;   // a dead consumer must not freeze the topic forever
    mq_timedsend(mq, wire.c_str(), wire.size() + 1, 0, &ts);
    mq_close(mq);
}

std::string Topic::encodeWire(std::int32_t offset, const Message& msg) {
    return std::to_string(offset) + ":" +
    std::to_string(msg.key.size()) + ":" +
    msg.key + msg.value;
}

void Topic::enqueueMessage(std::string key, std::string value) {
    push([this, m = Message{std::move(key), std::move(value)}]() {
        std::int32_t off;
        {
            std::lock_guard<std::mutex> lock(mtx);
            off = static_cast<std::int32_t>(content.size());
            content.push_back(m);
        }
        deliverToMatchingConsumers(off, m);
    });
}

void Topic::enqueueSubscribe(const std::string& prefix, const std::string& client_id,
                             std::int32_t start_offset, const std::string& ipc) {
    push([this, prefix, client_id, start_offset, ipc]() {
        // Same thread as the live delivery: nothing can be appended between
        // these two steps, so no duplicate and no gap.
        subscribe(prefix, client_id);
        auto backlog = messagesFrom(start_offset);

        for (const auto& [off, msg] : backlog) {
            if (prefix.empty() || msg.key.rfind(prefix, 0) == 0)
                sendWire(ipc, encodeWire(off, msg));
        }
    });
}

void Topic::push(std::function<void()> task) {
    {
        std::lock_guard<std::mutex> lock(mtx);
        tasks.push(std::move(task));
    }
    cv.notify_one();
}

void Topic::processLoop() {
    while (true) {
        std::function<void()> task;
        {
            std::unique_lock<std::mutex> lock(mtx);
            cv.wait(lock, [this]() {
                return stop_requested.load() || !tasks.empty();
            });
            if (stop_requested.load() && tasks.empty())
                break;
            task = std::move(tasks.front());
            tasks.pop();
        }
        task();   // executed without holding mtx
    }
}

void Topic::deliverToMatchingConsumers(std::int32_t msg_offset, const Message& msg) {
    if (clients_map == nullptr || clients_mtx == nullptr)
        return;

    std::vector<std::string> matched_ids;
    {
        std::lock_guard<std::mutex> lock(mtx);
        matched_ids = consumers.match(msg.key);
    }

    const std::string wire = encodeWire(msg_offset, msg);

    for (const std::string& sub_id : matched_ids) {
        std::string ipc;
        {
            std::lock_guard<std::mutex> lock(*clients_mtx);
            Subscriber* sub = clients_map->find(sub_id);
            if (sub == nullptr || !sub->isConnected()
                || sub->getTopicName() != name
                || msg_offset < sub->getOffset())
                continue;
            ipc = sub->getIpcPath();  // copy, then release the lock
        }
        sendWire(ipc, wire);  // no mutex held here
    }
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

std::vector<std::pair<std::int32_t, Message>> Topic::messagesFrom(std::int32_t start_offset) {
    std::lock_guard<std::mutex> lock(mtx);
    std::vector<std::pair<std::int32_t, Message>> result;
    if (start_offset < 0)
        start_offset = 0;
    std::size_t idx = static_cast<std::size_t>(start_offset);
    for (; idx < content.size(); ++idx)
        result.emplace_back(static_cast<std::int32_t>(idx), content[idx]);
    return result;
}
