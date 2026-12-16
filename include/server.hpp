#pragma once

#include <iostream>
#include <csignal>
#include <mqueue.h>
#include <string>
#include <vector>
#include <memory>
#include <mutex>
#include "subscriber.hpp"
#include "topic.hpp"
#include "utils.hpp"
#include "hashmap.hpp"


extern volatile sig_atomic_t running;

class Server
{

  private:
    std::vector<std::unique_ptr<Topic>> topics;
    mutable std::mutex                  topics_mtx;
    Hashmap                             clients;
    std::string                         queue_name;
    mqd_t                               main_mq;
    mutable std::mutex                  clients_mtx;
    bool                                failed = false;

    void        dispatcher(const    std::string& cmd);
    void        createTopic(std::string content);
    void        listTopic(std::string   content);
    void        infoClient(std::string  content);
    void        produceCheck(std::string content);
    void        produceMsg(std::string content);
    void        produceRawMsg(std::string content);
    void        handleSubscribe(std::string content);
    void        ackOffset(std::string content);
    void        disconnectClient(std::string content);
    void        shutdownConsumers(mqd_t mq, char* buffer, std::size_t size);
    std::size_t connectedCount();

  public:
    Server();
    ~Server();

    void receiver();
    bool hasFailed() const { return failed; }

    Topic*  getTopic(const std::string& name);
    void    addTopic(const std::string& name);
};
