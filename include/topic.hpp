#pragma once

#include <string>
#include <vector>
#include <mutex>
#include "prefix_tree.hpp"

class Topic {

    private:
        std::string                 name;
        std::vector<std::string>    content;
        PrefixTree                  consumers;
        std::mutex                  mtx;

    public:
        Topic(std::string name);

        void        addMessage(std::string msg);
        std::string getMsg(int i);
        std::string getName();
        bool        subscribe(const std::string& prefix, const std::string& consumer);
        bool        unsubscribe(const std::string& prefix, const std::string& consumer);
        std::vector<std::string> consumersFor(const std::string& key);
};
