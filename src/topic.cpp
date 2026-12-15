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

bool Topic::subscribe(const std::string& prefix, const std::string& consumer) {
    std::lock_guard<std::mutex> lock(mtx);
    return consumers.insert(prefix, consumer);
}
std::vector<std::string> Topic::consumersFor(const std::string& key) {
    std::lock_guard<std::mutex> lock(mtx);
    return consumers.match(key);
}
