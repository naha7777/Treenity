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

class Topic {

    private:
        std::string                         name;
        std::vector<std::string>            content;
        PrefixTree                          consumers;
        Hashmap*                            clients_map;
        std::mutex*                         clients_mtx;

        std::mutex                          mtx;
        std::condition_variable             cv;
        std::queue<std::function<void()>>   tasks;
        std::atomic<bool>                   stop_requested{false};
        std::thread                         worker;

        void processLoop();
        void push(std::function<void()> task);
        static void sendWire(const std::string& ipc, const std::string& wire);
        void deliverToMatchingConsumers(std::int32_t msg_offset, const std::string& msg);

    public:
        Topic(std::string name, Hashmap* clients = nullptr, std::mutex* clients_mtx = nullptr);
        ~Topic();

        Topic(const Topic&) = delete;
        Topic& operator=(const Topic&) = delete;
        Topic(Topic&&) = delete;
        Topic& operator=(Topic&&) = delete;

        void                        enqueueMessage(std::string msg);
        void                        enqueueSubscribe(const std::string& prefix, const std::string& client_id,
                                                     std::int32_t start_offset, const std::string& ipc);
        void                        addMessage(std::string msg);
        std::string                 getMsg(int i);
        std::string                 getName();
        bool                        subscribe(const std::string& prefix, const std::string& consumer);
        bool                        unsubscribe(const std::string& prefix, const std::string& consumer);
        std::vector<std::string>    consumersFor(const std::string& key);
        std::vector<std::pair<std::int32_t, std::string>> messagesFrom(std::int32_t start_offset);
};
