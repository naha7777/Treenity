#pragma once

#include <string>
#include <vector>
#include <queue>
#include <mutex>
#include <condition_variable>
#include <thread>
#include <atomic>
#include <functional>
#include <cstdint>
#include "prefix_tree.hpp"

class Hashmap;

// A message is stored as two separate fields: a key containing ':' or a value
// containing '\0' (possible with --raw) must come out exactly as it went in.
struct Message
{
    std::string key;
    std::string value;
};

class Topic {

    private:
        std::string                         name;
        std::vector<Message>                content;
        PrefixTree                          consumers;
        Hashmap*                            clients_map;
        std::mutex*                         clients_mtx;

        std::mutex                          mtx;
        std::condition_variable             cv;
        std::queue<std::function<void()>>   tasks;
        std::atomic<bool>                   stop_requested{false};
        std::thread                         worker;

        void    processLoop();
        void    push(std::function<void()> task);
        void    deliverToMatchingConsumers(std::int32_t msg_offset, const Message& msg);
        void    dropConsumer(const std::string &id, const std::string &ipc);
        static bool sendWire(const std::string& ipc, const std::string& wire);
        static std::string  encodeWire(std::int32_t offset, const Message& msg);

      public:
        Topic(std::string name, Hashmap* clients = nullptr, std::mutex* clients_mtx = nullptr);
        ~Topic();

        Topic(const Topic&) = delete;
        Topic& operator=(const Topic&) = delete;
        Topic(Topic&&) = delete;
        Topic& operator=(Topic&&) = delete;

        void    enqueueMessage(std::string key, std::string value);
        void    enqueueSubscribe(const std::string& prefix, const std::string& client_id,
                                 std::int32_t start_offset, const std::string& ipc);
        bool    subscribe(const std::string& prefix, const std::string& consumer);
        bool    unsubscribe(const std::string& prefix, const std::string& consumer);
        std::string getName();
        std::vector<std::string>    consumersFor(const std::string& key);
        std::vector<std::pair<std::int32_t, Message>> messagesFrom(std::int32_t start_offset);
};
