#pragma once

#include <string>
#include <vector>
#include <queue>
#include <mutex>
#include <condition_variable>
#include <thread>
#include <atomic>
#include "prefix_tree.hpp"

class Hashmap;

class Topic {

    private:
        std::string                 name;
        std::vector<std::string>    content;
        PrefixTree                  consumers;
        Hashmap*                    clients_map;

        std::mutex                  mtx;
        std::condition_variable     cv;
        std::queue<std::string>     pending_msgs;
        std::atomic<bool>           stop_requested{false};
        std::thread                 worker;

        void processLoop();
        void deliverToMatchingConsumers(std::int32_t msg_offset, const std::string& msg);

    public:
        explicit Topic(std::string name, Hashmap* clients = nullptr);
        ~Topic();

        Topic(const Topic&) = delete;
        Topic& operator=(const Topic&) = delete;
        Topic(Topic&&) = delete;
        Topic& operator=(Topic&&) = delete;

        void                        enqueueMessage(std::string msg);
        void                        addMessage(std::string msg);
        std::string                 getMsg(int i);
        std::string                 getName();
        bool                        subscribe(const std::string& prefix, const std::string& consumer);
        bool                        unsubscribe(const std::string& prefix, const std::string& consumer);
        std::vector<std::string>    consumersFor(const std::string& key);
        std::vector<std::pair<std::int32_t, std::string>> messagesFrom(std::int32_t start_offset);
};