#pragma once

#include <csignal>
#include <cstdint>
#include <mqueue.h>
#include <string>

extern volatile sig_atomic_t running;

class Client {
    private:
        std::string server_id;
        std::string reply_id;
        mqd_t       reply_mq;

        int     initReplyQueue();
        void    closeReplyQueue();
        int     sendRequest(const std::string& msg, std::string& response);
        bool    receiveMessage(mqd_t mq, std::string& out, int timeout_sec);

    public:
        explicit Client(const std::string& server_id);
        ~Client();

        // A Client owns a mqd_t: copying it would close/unlink the queue twice
        Client(const Client&) = delete;
        Client &operator=(const Client &) = delete;

        int create(const std::string& topic_name);
        int list();
        int produce(const std::string& topic_name, bool raw);
        int subscribe(const std::string& topic_name,
                      const std::string& sub_name,
                      const std::string& prefix,
                      std::int32_t offset,
                      bool has_offset,
                      bool raw);
        int info(const std::string& sub_name);
};