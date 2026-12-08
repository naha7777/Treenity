/*
    /===========================================\
    |				   Include				    |
    \===========================================/
*/

#include <iostream>
#include <mqueue.h>
#include <csignal>
#include <cstdio>
#include <cerrno>
#include <vector>
#include "utils.cpp"
#include <cstring>
// #include "json.hpp"
// using json = nlohmann::json;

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

        // std::string info() {
        //     json j;
        //     j["name"] = this->name;
        //     j["topics"] = this->topics[0].getName();
        //     j["offsets"] = this->offsets[0];
        //     return j.dump(4);
        // }

};

/*
    /===========================================\
    |				  Function				    |
    \===========================================/
*/

// Volatile var is never set in cache as it can change out of the program code range
// We use it to handle ctrl+C signal
volatile sig_atomic_t running = 1;

// Set running to false if a sigint is catch
void handle_sigint(int) {
    running = 0;
}

// Init a new topic from the client call and answer the result to it
void createTopic(std::string content) {
    
    // Parsing
    trimPrefix(content, "CREATE: ");
    std::string id = content.substr(content.rfind("id:"));
    trimPrefix(id, "id:");
    std::cout << id << std::endl;

    // Response
    mqd_t mq = mq_open(id.c_str(), O_CREAT | O_WRONLY, 0666, nullptr);
    const char* msg = "OK";
    mq_send(mq, msg, strlen(msg) + 1, 0);

    mq_close(mq);
}

// Answer to the client call with the proper function
void dispatcher(char *str) {
    std::string cmd = std::string(str);

    // There is no easy switch case for string, so let's else if  
    if (hasPrefix(cmd, "CREATE: ")) {
        createTopic(cmd);
    }
}

// Init and listen the POSIX queue
void receiver() {
    struct mq_attr attr{};
    attr.mq_maxmsg = 10;
    attr.mq_msgsize = 256;

    // Queue name is set as "/queue_" followed by the server pid
    std::string name = "/queue_" + std::to_string(getpid());

    // Permission is 0600 so only user can read and write as it is a private server
    mqd_t mq = mq_open(name.c_str(), O_RDONLY | O_CREAT | O_EXCL, 0600, &attr);
    if (mq == (mqd_t)-1 && errno == EEXIST) { perror("mq_open"); return; }
    mq_getattr(mq, &attr);

    std::cout << "Server started, IPC id: " << name.c_str() << std::endl;

    char* buffer = new char[attr.mq_msgsize + 1];

    // Listening loop
    while (running) {
        ssize_t n = mq_receive(mq, buffer, attr.mq_msgsize, nullptr);
        if (n == -1) {
            if (errno == EINTR) continue;
            perror("mq_receive");
            break;
        }
        buffer[n] = '\0';
        std::cout << "Received: " << buffer << std::endl;
        dispatcher(buffer);
    }

    // Closing on sig catch, properly closing resources
    std::cout << "Clean stop..." << std::endl;
    delete[] buffer;
    mq_close(mq);
    mq_unlink(name.c_str());
}

/*
    /===========================================\
    |				     Main  				    |
    \===========================================/
*/

int main() {
    // Set a mask to catch ctrl+C sig
    struct sigaction sa{};
    sa.sa_handler = handle_sigint;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    sigaction(SIGINT, &sa, nullptr);

    receiver();
}
