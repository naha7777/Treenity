#pragma once

#include <string>
#include <vector>
#include "topic.hpp"
// #include "json.hpp"
// using json = nlohmann::json;

class ClientInfo {

    private:
        std::string         name;
        std::vector<Topic>  topics;
        std::vector<int>    offsets;

    public:
        ClientInfo(std::string name) {
            this->name = name;
        }

        void subscribe(Topic topic, int offset = 0) {
            this->topics.push_back(topic);
            this->offsets.push_back(offset);
        }

        // std::string info() {
        //     json j;
        //     j["name"] = this->name;
        //     j["topics"] = this->topics[0].getName();
        //     j["offsets"] = this->offsets[0];
        //     return j.dump(4);
        // }

};