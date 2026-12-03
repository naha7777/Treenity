// /===========================================\
// |				  Include				   |
// \===========================================/

#include <iostream>
#include <mqueue.h>
#include <csignal>
#include <cstdio>
#include <cerrno>
#include <vector>
#include "json.hpp"
using json = nlohmann::json;

class Topic {

    private:
        std::string                 name;
        std::vector<std::string>    content;

    public:
        Topic(std::string name) {
                this->name = name;
        }

        void addMessage(std::string msg) {
            content.push_back(msg);
        }

        std::string getMsg(int i) {
            return content[i];
        }

        std::string getName() {
            return name;
        }
};

class Client {

    private:
        std::string         name;
        std::vector<Topic>  topics;
        std::vector<int>   offsets;

    public:
        Client(std::string name) {
            this->name = name;
        }

        void subscribe(Topic topic, int offset = 0) {
            this->topics.push_back(topic);
            this->offsets.push_back(offset);
        }

        std::string info() {
            json j;
            j["name"] = this->name;
            j["topics"] = this->topics[0].getName();
            j["offsets"] = this->offsets[0];
            return j.dump(4);
        }

};

// /===========================================\
// |				 Function				   |
// \===========================================/

// Volatile var is never set in cache as it can change out of the program code range
// We use it to handle ctrl+C signal
volatile sig_atomic_t running = 1;

void handle_sigint(int) {
    running = 0;
}
