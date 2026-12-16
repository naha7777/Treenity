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

    void    dispatcher(const    std::string& cmd);
    void    createTopic(std::string content);
    void    listTopic(std::string   content);
    void    infoClient(std::string  content);
    void    produceMsg(std::string content);
    void    produceRawMsg(std::string content);
    void    reply(const std::string& reply_id, const std::string& msg);
    void    handleSubscribe(std::string content);
    void    ackOffset(std::string content);
    void    disconnectClient(std::string content);

  public:
    Server();
    ~Server();

    void receiver();

    Topic*                                  getTopic(const std::string& name);
    std::vector<std::unique_ptr<Topic>>*    getTopics();
    void                                    addTopic(const std::string& name);
};
