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
#include<ctime>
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

class Server {

    private:
        std::vector<Topic>          topics;
        std::vector<Client>         clients;

    public:

        std::vector<Topic>* getTopics() {
            return &topics;
        }
        
        Topic* getTopic(std::string name) {
            for (Topic& t : this->topics) {
                if (name == t.getName()) {
                    return &t;
                }
            }
            return NULL;
        }

        std::vector<Client>* getCLients() {
            return &clients;
        }

        void AddTopic(Topic topic) {
            this->topics.push_back(topic);
        }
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
void createTopic(std::string content, Server& serv) {

    // Parsing
    trimPrefix(content, "CREATE:");

    std::string id = content.substr(content.rfind(":"));
    trimPrefix(id, ":");

    std::string name = content.substr(0, content.rfind(":"));

    // check for error
    Topic* check = serv.getTopic(name);
    std::string msg = "";
    
    if (check != nullptr) {
        msg = "Error: TOPIC_EXISTS";
    } else {
        // Init Topic
        Topic topic = Topic(name);
        serv.AddTopic(topic);
        msg = "OK";
    }

    // Response
    mqd_t mq = mq_open(id.c_str(), O_CREAT | O_WRONLY, 0666, nullptr);
    mq_send(mq, msg.c_str(), strlen(msg.c_str()) + 1, 0);

    mq_close(mq);
}

void listTopic(std::string content, Server& serv) {

    // Parsing
    std::string id = content.substr(content.rfind(":"));
    trimPrefix(id, ":");

    // check for error
    std::vector<Topic> topics = *serv.getTopics();
    std::string msg = "";

    // Generate message

    if (topics.size() == 0) {
        msg += "No topics created yet.";
    } else {
        for (Topic& t : topics) {
            msg += t.getName();
            msg += ",";
        }
        msg.pop_back();
    }

    // Response
    mqd_t mq = mq_open(id.c_str(), O_CREAT | O_WRONLY, 0666, nullptr);
    mq_send(mq, msg.c_str(), strlen(msg.c_str()) + 1, 0);

    mq_close(mq);
}

// Answer to the client call with the proper function
void dispatcher(char *str, Server& serv) {
    std::string cmd = std::string(str);

    // There is no easy switch case for string, so let's else if  
    if (hasPrefix(cmd, "CREATE:")) {
        createTopic(cmd, serv);
    } else if (hasPrefix(cmd, "LIST")) {
        listTopic(cmd, serv);
    }
}

// Init and listen the POSIX queue
void receiver(Server& serv) {
    struct mq_attr attr{};
    attr.mq_maxmsg = 10;
    attr.mq_msgsize = 256;

    // Queue name is set as "/queue_" followed by the server pid
    std::string name = "/queue_" + std::to_string(getpid());

    // Permission is 0600 so only user can read and write as it is a private server
    mqd_t mq = mq_open(name.c_str(), O_RDONLY | O_CREAT | O_EXCL, 0600, &attr);
    if (mq == (mqd_t)-1 && errno == EEXIST) { perror("mq_open"); return; }
    mq_getattr(mq, &attr);

    std::cout << name.c_str() << std::endl;

    char* buffer = new char[attr.mq_msgsize + 1];

    // Listening loop, added a timeout to prevent getting stuck if a signal
	// arrives between `while(running)` and `mq_receive`
    while (running) {
		struct timespec timeout{};
		clock_gettime(CLOCK_REALTIME, &timeout);
		timeout.tv_sec += 1;

        ssize_t n = mq_timedreceive(mq, buffer, attr.mq_msgsize, nullptr, &timeout);
        if (n == -1) {
            if (errno == EINTR || errno == ETIMEDOUT) continue;
            perror("mq_timedreceive");
            break;
        }
        buffer[n] = '\0';
        dispatcher(buffer, serv);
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
	sigaction(SIGTERM, &sa, nullptr);

    Server serv;

    receiver(serv);
}
