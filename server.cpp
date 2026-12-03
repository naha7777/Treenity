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
