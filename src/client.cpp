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
#include <cstdint>
#include <ctime>
#include <cerrno>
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

// Ask the server for its topics and look for `topic` in the answer.
// Returns 0 if it exists, 2 if it does not, or the code of send() (1 or 3).
static int checkTopic(const std::string& server_ipc, const std::string& topic) {
    std::string id = server_ipc;   // send() takes a non-const reference
    std::string response;
    int code = send(id, "LIST", response);
    if (code != 0)
        return code;

    // response = "topic1,topic2,..." (empty if there is no topic)
    std::stringstream ss(response);
    std::string name;
    while (std::getline(ss, name, ',')) {
        if (name == topic)
            return 0;
    }
    return 2;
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

    // Check the topic BEFORE reading stdin, so an empty input is also detected
    int check = checkTopic(id, argv[3]);
    if (check != 0) {
        if (check == 2)
            std::cerr << "Error: Topic does not exist" << std::endl;
        return check;
    }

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

static void printRawRecord(std::int32_t offset, const std::string& key, const std::string& value) {
    std::int32_t ks = static_cast<std::int32_t>(key.size());
    std::int32_t vs = static_cast<std::int32_t>(value.size());

    std::cout.write(reinterpret_cast<const char*>(&offset), sizeof(offset));
    std::cout.write(reinterpret_cast<const char*>(&ks), sizeof(ks));
    std::cout.write(key.data(), ks);
    std::cout.write(reinterpret_cast<const char*>(&vs), sizeof(vs));
    std::cout.write(value.data(), vs);
    std::cout.flush();
}

// Send a message to the server without waiting for any answer (used for ACK)
static bool sendNoReply(const std::string& server_ipc, const std::string& msg) {
    mqd_t mq = mq_open(server_ipc.c_str(), O_WRONLY);
    if (mq == (mqd_t)-1)
        return false;

    struct timespec ts{};
    clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_sec += 1; // do not block forever if the server queue is full

    // size() and not size() + 1: no trailing '\0', the server parses a number
    bool ok = (mq_timedsend(mq, msg.c_str(), msg.size(), 0, &ts) != -1);
    mq_close(mq);
    return ok;
}

int subscribe(int argc, char* argv[]) {
    if (argc < 5) {
        std::cerr << "Error: Bad arguments" << std::endl;
        return 1;
    }

    std::string server_ipc = argv[1];
    std::string topic_name = argv[3];
    std::string sub_name   = argv[4];

    if (!isValidName(sub_name)) {
        std::cerr << "Error: invalid client name" << std::endl;
        return 1;
    }

    std::string prefix;
    bool has_offset = false;
    std::int32_t offset = 0;
    bool raw_mode = false;

    for (int i = 5; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--prefix" && i + 1 < argc) {
            prefix = argv[++i];
        } else if (arg == "--offset" && i + 1 < argc) {
            // The offset must be a whole number >= 0 that fits in 32 bits
            // (std::stol made the client crash on "--offset abc")
            if (!parseInt32(argv[++i], offset) || offset < 0) {
                std::cerr << "Error: --offset must be a positive number" << std::endl;
                return 1;
            }
            has_offset = true;
        } else if (arg == "--raw") {
            raw_mode = true;
        } else {
            std::cerr << "Error: Unknown or incomplete option: " << arg << std::endl;
            return 1;
        }
    }

    struct mq_attr attr{};
    attr.mq_maxmsg = 10;
    attr.mq_msgsize = 2048;

    std::string sub_ipc = "/queue_" + std::to_string(getpid()) + "_sub";
    mq_unlink(sub_ipc.c_str());
    mqd_t sub_mq = mq_open(sub_ipc.c_str(), O_CREAT | O_EXCL | O_RDONLY, 0600, &attr);
    if (sub_mq == (mqd_t)-1) {
        perror("mq_open consumer");
        return 3;
    }

    std::string req = "SUBSCRIBE:" + topic_name + ":" + sub_name + ":" + prefix + ":"
                    + (has_offset ? "1:" : "0:") + std::to_string(offset) + ":" + sub_ipc;
    std::string response;
    int code = send(server_ipc, req, response);
    if (code != 0) {
        mq_close(sub_mq);
        mq_unlink(sub_ipc.c_str());
        return code;
    }

    if (response != "OK") {
        std::cerr << response << std::endl;
        mq_close(sub_mq);
        mq_unlink(sub_ipc.c_str());
        return 2;
    }

    std::cout << "subscribed to " << topic_name << std::endl;

    std::vector<char> buf(attr.mq_msgsize + 1);
    while (running) {
        struct timespec ts{};
        clock_gettime(CLOCK_REALTIME, &ts);
        ts.tv_sec += 1;

        ssize_t n = mq_timedreceive(sub_mq, buf.data(), attr.mq_msgsize, nullptr, &ts);
        if (n == -1) {
            if (errno == EINTR || errno == ETIMEDOUT) {
                continue;
            }
            perror("mq_timedreceive consumer");
            code = 3;
            break;
        }

        std::string incoming(buf.data());
        std::size_t colon = incoming.find(':');
        if (colon == std::string::npos) {
            continue;
        }

        std::int32_t msg_offset = static_cast<std::int32_t>(std::stol(incoming.substr(0, colon)));
        std::string payload = incoming.substr(colon + 1);

        if (raw_mode) {
            std::size_t kv_sep = payload.find(':');
            std::string key = (kv_sep != std::string::npos) ? payload.substr(0, kv_sep) : payload;
            std::string val = (kv_sep != std::string::npos) ? payload.substr(kv_sep + 1) : "";
            printRawRecord(msg_offset, key, val);
        } else {
            std::cout << payload << std::endl;
        }

        // Acknowledge: the next offset we want is N + 1
        if (!sendNoReply(server_ipc, "ACK:" + sub_name + ":" + std::to_string(msg_offset + 1))) {
            std::cerr << "Error: server unreachable" << std::endl;
            code = 3;
            break;
        }
    }

    // Tell the server we are leaving: it frees our name and keeps our offset
    sendNoReply(server_ipc, "DISCONNECT:" + sub_name);

    mq_close(sub_mq);
    mq_unlink(sub_ipc.c_str());
    return (code == 3) ? 3 : 0;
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
    } else if (cmd == "subscribe") {
        if (argc < 5) {
            std::cerr << "Error: Bad arguments" << std::endl;
            std::cerr << "Input example: ./client <ipc_identifier> subscribe <topic_name> <subscriber_name> [--prefix <prefix>] [--offset <offset>] [--raw]" << std::endl;
            return 1;
        }
        return subscribe(argc, argv);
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
