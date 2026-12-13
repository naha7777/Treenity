#include "topic.hpp"

Topic::Topic(std::string name) {
    this->name = name;
}

void Topic::addMessage(std::string msg) {
    content.push_back(msg);
}

std::string Topic::getMsg(int i) {
    return content[i];
}

std::string Topic::getName() {
    return name;
}