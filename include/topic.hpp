#pragma once

#include <string>
#include <vector>

class Topic {

    private:
        std::string                 name;
        std::vector<std::string>    content;

    public:
        Topic(std::string name);

        void        addMessage(std::string msg);
        std::string getMsg(int i);
        std::string getName();
};