/*
    /===========================================\
    |				   Include				    |
    \===========================================/
*/

#include <mqueue.h>
#include <cstring>
#include <sys/wait.h>
#include <iostream>
#include <vector>
#include <sstream>
#include "utils.hpp"

/*
    /===========================================\
    |				   Function				    |
    \===========================================/
*/

// Volatile var is never set in cache as it can change out of the program code range
// We use it to handle ctrl+C signal
volatile sig_atomic_t running = 1;

// Set running to false if a sigint is catch
void handle_sigint(int) {
    running = 0;
}

// Send a basic message to id queue, use for debugging
void sender(std::string id) {
    mqd_t mq = mq_open(id.c_str(), O_CREAT | O_WRONLY, 0666, nullptr);
    const char* msg = "Hello via message queue!";
    mq_send(mq, msg, strlen(msg) + 1, 0);

    mq_close(mq);
}

// Listen
bool listen(mqd_t lmq, std::string& response) {
    struct mq_attr attr{};
    if (mq_getattr(lmq, &attr) == -1) { perror("mq_getattr"); return false; }

    std::vector<char> buffer(attr.mq_msgsize + 1);
    ssize_t n = mq_receive(lmq, buffer.data(), attr.mq_msgsize, nullptr);
    if (n == -1) { perror("mq_receive"); return false; }

    response = std::string(buffer.data());
    return true;
}

int send(std::string& id, std::string msg, std::string& response) {
    struct mq_attr attr{};
    attr.mq_maxmsg = 10;
    attr.mq_msgsize = 2048;

    // Listening queue
    std::string cid = "/queue_" + std::to_string(getpid());
    mqd_t lmq = mq_open(cid.c_str(), O_CREAT | O_EXCL | O_RDONLY, 0600, &attr);
    if (lmq == (mqd_t)-1) { perror("mq_open reply"); return 1; }

    // Sending queue
    mqd_t mq = mq_open(id.c_str(), O_WRONLY);
    int code = 0;

    if (mq == (mqd_t)-1) {
        perror("mq_open server");
        code = 1;
    } else {
        // Creating and sending msg
        std::string payload = msg + ":" + cid;
        if (mq_send(mq, payload.c_str(), payload.size() + 1, 0) == -1) {
            perror("mq_send");
            code = 3;
        } else if (!listen(lmq, response)) {
            code = 3;
        }
        mq_close(mq);
    }
    mq_close(lmq);
    mq_unlink(cid.c_str());
    return code;
}

// Ask server to create a new topic
// Create a unique queue so server can answer and give result
int create(std::string id, const std::string& name) {
    std::string response;
    int code = send(id, "CREATE:" + name, response);

    if (code != 0) return code;

    if (response == "OK") {
        std::cout << "topic created" << std::endl;
        return 0;
    }
    std::cerr << response << std::endl;
    return 2;
}

int list(std::string id) {
    std::string response;
    int code = send(id, "LIST", response);

    if (code != 0) return code;

    if (hasPrefix(response, "Error:")) {
        std::cerr << response << std::endl;
        return 2;
    }
    std::cout << response << std::endl;
    return 0;
}

int info(std::string id, const std::string& name) {
    std::string response;
    int code = send(id, "INFO:" + name, response);

    if (code != 0) return code;

    if (hasPrefix(response, "Error:")) {
        std::cerr << response << std::endl;
        return 2;
    }
    std::cout << response << std::endl;
    return 0;
}

int produce(int argc, char* argv[]) {
    std::string id(argv[1]);
    std::string response;
    std::string line;
    int code = 0;
    int32_t ks;
    
    // raw msg
    if (argc == 5 && std::string(argv[4]) == "--raw") {

        while(std::cin.read(reinterpret_cast<char*>(&ks), sizeof(ks))) {
            line = "";

            std::string key(ks, '\0');
            // Truncated msg
            if (!std::cin.read(&key[0], ks)) {
                std::cerr << "Error: Message is truncated" << std::endl;
                return 1;
            }
        
            int32_t vs;
            if (!std::cin.read(reinterpret_cast<char*>(&vs), sizeof(vs))) {
                std::cerr << "Error: Message is truncated" << std::endl;
                return 1;
            }
            // Invalid size
            if (vs + ks < 0 || vs + ks > 1024) {
                std::cerr << "Error: Invalid message size" << std::endl;
                return 1;
            }

            std::string value(vs, '\0');
            // Truncated msg
            if (!std::cin.read(&value[0], vs)) {
                std::cerr << "Error: Message is truncated" << std::endl;
                return 1;
            }

            line.append(reinterpret_cast<const char*>(&ks), sizeof(ks));
            line.append(key);
            line.append(reinterpret_cast<const char*>(&vs), sizeof(vs));
            line.append(value);
            code = send(id, "PRODUCE_RAW:" + std::string(argv[3]) + ":" + line, response);

            // Error management
            if (hasPrefix(response, "Error:")) {
                std::cerr << response << std::endl;
                return 2;
            }
        }

    // basic msg
    } else {

        while (std::getline(std::cin, line)) {
            if (line.empty()) continue;
            code = send(id, "PRODUCE:" + std::string(argv[3]) + ":" + line, response);
            // std::cout << line << std::endl;
            
            // Error Management
            if (hasPrefix(response, "Error:")) {
                std::cerr << response << std::endl;
                return 2;
            }
        }
    }
    return code;
}

int dispatcher(int argc, char *argv[]) {
    std::string servid = argv[1];
    std::string cmd = std::string(argv[2]);

    if (cmd == "create") {
        if (argc < 4) {
            std::cout << "Error: Bad arguments" << std::endl;
            std::cout << "Input example: ./client <ipc_identifier> create <topic_name>" << std::endl;
            return 2;
        }
       return create(servid, argv[3]);
    } else if (cmd == "list") {
        return list(servid);
    } else if (cmd == "produce") {
        if (argc < 4) {
            std::cout << "Error: Bad arguments" << std::endl;
            std::cout << "Input example: ./client <ipc_identifier> produce <topic_name> [--raw] <message>" << std::endl;
            return 2;
        }
        return produce(argc, argv);
    } else if (cmd == "info") {
        if (argc < 4) {
            std::cerr << "Error: Bad arguments" << std::endl;
            std::cerr << "Input example: ./client <ipc_identifier> info <subscriber_name>" << std::endl;
            return 1;
        }
        if (!isValidName(argv[3])) {
            std::cerr << "Error: invalid client name" << std::endl;
            return 1;
        }
        return info(servid, argv[3]);
    }
    return 0;
}

/*
    /===========================================\
    |				     Main  				    |
    \===========================================/
*/

int main(int argc, char* argv[]) {
    if (argc < 3) return 1;
        // Set a mask to catch ctrl+C sig
        struct sigaction sa{};
        sa.sa_handler = handle_sigint;
        sigemptyset(&sa.sa_mask);
        sa.sa_flags = 0;
        sigaction(SIGINT, &sa, nullptr);
		sigaction(SIGTERM, &sa, nullptr);

        return dispatcher(argc, argv);
    }