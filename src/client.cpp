/*
    /===========================================\
    |				   Include				    |
    \===========================================/
*/

#include "client.hpp"
#include "utils.hpp"
#include "protocol.hpp"

#include <mqueue.h>
#include <cstring>
#include <sys/wait.h>
#include <sstream>
#include <cstdint>
#include <cerrno>
#include <cstdio>
#include <ctime>
#include <iostream>
#include <unistd.h>
#include <vector>

volatile sig_atomic_t running = 1;

Client::Client(const std::string& server_id)
    : server_id(server_id),
      reply_id("/queue_" + std::to_string(getpid())),
      reply_mq((mqd_t)-1) {}

Client::~Client() {
    if (reply_mq != (mqd_t)-1) {
        mq_close(reply_mq);
        mq_unlink(reply_id.c_str());
        reply_mq = (mqd_t)-1;
    }
}

int Client::initReplyQueue() {
    if (reply_mq != (mqd_t)-1) {
        return 0;
    }

    struct mq_attr attr{};
    attr.mq_maxmsg = QUEUE_MAXMSG;
    attr.mq_msgsize = QUEUE_MSGSIZE;

    reply_mq = mq_open(reply_id.c_str(), O_CREAT | O_EXCL | O_RDONLY, 0600, &attr);
    if (reply_mq == (mqd_t)-1) {
        perror("mq_open reply");
        return 1;
    }
    return 0;
}

// One attempt, with a timeout. On failure errno tells why
// (ETIMEDOUT: nothing yet, EINTR: signal, other: real error).
// The size returned by mq_timedreceive is used: no reliance on a final '\0',
// so binary data (--raw) will work too.
bool Client::receiveMessage(mqd_t mq, std::string& out, int timeout_sec) {
    std::vector<char> buffer(QUEUE_MSGSIZE);

    struct timespec timeout{};
    clock_gettime(CLOCK_REALTIME, &timeout);
    timeout.tv_sec += timeout_sec;

    ssize_t n = mq_timedreceive(mq, buffer.data(), buffer.size(), nullptr, &timeout);
    if (n == -1)
        return false;

    out.assign(buffer.data(), n);
    // the server sends size()+1 bytes: drop exactly ONE trailing '\0'
    if (!out.empty() && out.back() == '\0')
        out.pop_back();
    return true;
}

// Send "<payload>:<reply queue>" to the server and wait for the answer.
// Returns 0 on success, 1 for a bad server id or an interruption,
// 3 for a communication error (server gone, no answer).
int Client::sendRequest(const std::string& payload, std::string& response) {

    if (initReplyQueue() != 0)
        return 1;

    mqd_t serv_mq = mq_open(server_id.c_str(), O_WRONLY);
    if (serv_mq == (mqd_t)-1) {
        perror("mq_open server");
        return 1;
    }

    std::string full_msg = payload + ":" + reply_id;
    int code = 0;

    if (mq_send(serv_mq, full_msg.data(), full_msg.size(), 0) == -1) {
        perror("mq_send"); code = 3;
    } else {
        // Wait 1 second at a time so that Ctrl+C is noticed,
        // and give up after REPLY_WAIT_SEC seconds without any answer
        int waited = 0;
        while(!receiveMessage(reply_mq, response, 1)) {
            if (!running) {
                std::cerr << "Error: interrupted" << std::endl;
                code = 1;
                break;
            }
            if (errno != ETIMEDOUT && errno != EINTR) {
                perror("mq_timedreceive");
                code = 3;
                break;
            }
            if (++waited >= REPLY_WAIT_SEC) {
                std::cerr << "Error: no answer from the server" << std::endl;
                code = 3;
                break;
            }
        }
    }

    mq_close(serv_mq);
    return code;
}

// Ask the server for its topics and look for `topic` in the answer.
// Returns 0 if it exists, 2 if it does not, or the code of send() (1 or 3).
// static int checkTopic(const std::string& server_id, const std::string& topic) {
//     std::string id = server_id;   // send() takes a non-const reference
//     std::string response;
//     int code = sendRequest("LIST:" + , response);
//     if (code != 0)
//         return code;

//     // response = "topic1,topic2,..." (empty if there is no topic)
//     std::stringstream ss(response);
//     std::string name;
//     while (std::getline(ss, name, ',')) {
//         if (name == topic)
//             return 0;
//     }
//     return 2;
// }

// Ask server to create a new topic
// Create a unique queue so server can answer and give result


int Client::create(const std::string& topic_name) {
    std::string response;
    int code = sendRequest("CREATE:" + topic_name, response);
    if (code != 0)
        return code;
    if (response == "OK") {
        std::cout << "topic created" << std::endl;
        return 0;
    }
    std::cerr << response << std::endl;
    return 2;
}

int Client::list() {
    std::string response;
    int code = sendRequest("LIST", response);
    if (code != 0)
        return code;
    if (hasPrefix(response, "Error:")) {
        std::cerr << response << std::endl;
        return 2;
    }
    if (response.empty())
    std::cerr << "No topics created yet" << std::endl;
    std::cout << response << std::endl;
    return 0;
}

int Client::info(const std::string& name) {
    std::string response;
    int code = sendRequest("INFO:" + name, response);
    if (code != 0)
        return code;
    if (hasPrefix(response, "Error:")) {
        std::cerr << response << std::endl;
        return 2;
    }
    std::cout << response << std::endl;
    return 0;
}

int Client::produce(const std::string& topic_name, bool raw) {
    std::string response;
    std::string line;
    int code = 0;

    // Check the topic BEFORE reading stdin, so an empty input is also detected.
    // The server is the one that knows the topics: we only ask it.
    {
        std::string answer;
        int check = sendRequest("PRODUCE_CHECK:" + topic_name, answer);
        if (check != 0)
            return check;
        if (answer != "OK") {
            std::cerr << answer << std::endl;
            return 2;
        }
    }

    // raw msg
    if (raw) {
        // Format stdin : [keysize:int32][key][valuesize:int32][value],
        // little-endian

        // Modification to the car while loop
        // (std::cin.read(reinterpret_cast<char *>(&ks), sizeof(ks)))
        // returns an error if the size is incorrect, so it exits the loop
        // but without knowing whether it's an OEF or a truncated message
        while (true) {
            // Initialize ks to int32_t = 0 on each iteration because in C++ a
            // variable should only exist for as long as it is needed
            int32_t ks = 0;
            std::cin.read(reinterpret_cast<char *>(&ks), sizeof(ks));

            // gcount counts the number of bytes in cin, which should be 4 if
            // the message is OK, 0 if the message has ended, otherwise the
            // message is truncated
            if (std::cin.gcount() == 0)
                break;
            if (std::cin.gcount() != static_cast<std::streamsize>(sizeof(ks)))
            {
                std::cerr << "Error: Message is truncated" << std::endl;
                return 1;
            }
            if (ks < 0 || ks > 1024)
            {
                std::cerr << "Error: Invalid message size" << std::endl;
                return 1;
            }
            // Initialize `key` to 00xks, then copy the value from `cin.read`
            // into `key`

            std::string key(ks, '\0');
            if (ks > 0 && !std::cin.read(&key[0], ks))
            {
                std::cerr << "Error: Message is truncated" << std::endl;
                return 1;
            }

            // same as ks
            int32_t vs = 0;
            if (!std::cin.read(reinterpret_cast<char *>(&vs), sizeof(vs)))
            {
                std::cerr << "Error: Message is truncated" << std::endl;
                return 1;
            }

            if (vs < 0 || vs > 1024 - ks)
            {
                std::cerr << "Error: Invalid message size" << std::endl;
                return 1;
            }

            // same as key
            std::string value(vs, '\0');
            if (vs > 0 && !std::cin.read(&value[0], vs)) {
                std::cerr << "Error: Message is truncated" << std::endl;
                return 1;
            }

            // Initializes line, copies &ks, adds key, copies &vs, adds value
            line.assign(reinterpret_cast<const char *>(&ks), sizeof(ks));
            line.append(key);
            line.append(reinterpret_cast<const char *>(&vs), sizeof(vs));
            line.append(value);

            // The message was built but never sent: send it to the server
            code = sendRequest("PRODUCE_RAW:" + topic_name + ":" + line, response);
            if (code != 0)
                return code;

            // Error management
            if (hasPrefix(response, "Error:")) {
                std::cerr << response << std::endl;
                return 2;
            }
        }

    // basic msg
    } else {
        while (running && std::getline(std::cin, line))
        {
            if (line.empty())
                continue;
            code = sendRequest("PRODUCE:" + topic_name + ":" + line, response);
            if (code != 0)
                return code;
            if (hasPrefix(response, "Error:"))
            {
                std::cerr << response << std::endl;
                return 2;
            }
        }
    }
    return 0;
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
static bool sendNoReply(const std::string& server_id, const std::string& msg) {
    mqd_t mq = mq_open(server_id.c_str(), O_WRONLY);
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

// int subscribe(int argc, char* argv[]) {
int Client::subscribe(const std::string &topic_name,
                      const std::string &sub_name,
                      const std::string &prefix, std::int32_t offset,
                      bool has_offset, bool raw) {
    // if (argc < 5)
    // {
    //     std::cerr << "Error: Bad arguments" << std::endl;
    //     return 1;
    // }

    // std::string server_id = argv[1];
    // std::string topic_name = argv[3];
    // std::string sub_name   = argv[4];

    if (!isValidName(sub_name)) {
        std::cerr << "Error: invalid client name" << std::endl;
        return 1;
    }

    // std::string prefix;
    // bool has_offset = false;
    // std::int32_t offset = 0;
    // bool raw_mode = false;

    // for (int i = 5; i < argc; ++i) {
    //     std::string arg = argv[i];
    //     if (arg == "--prefix" && i + 1 < argc) {
    //         prefix = argv[++i];
    //     } else if (arg == "--offset" && i + 1 < argc) {
    //         // The offset must be a whole number >= 0 that fits in 32 bits
    //         // (std::stol made the client crash on "--offset abc")
    //         if (!parseInt32(argv[++i], offset) || offset < 0) {
    //             std::cerr << "Error: --offset must be a positive number" << std::endl;
    //             return 1;
    //         }
    //         has_offset = true;
    //     } else if (arg == "--raw") {
    //         raw_mode = true;
    //     } else {
    //         std::cerr << "Error: Unknown or incomplete option: " << arg << std::endl;
    //         return 1;
    //     }
    // }

    struct mq_attr attr{};
    attr.mq_maxmsg = QUEUE_MAXMSG;
    attr.mq_msgsize = QUEUE_MSGSIZE;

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
    int code = sendRequest(req, response);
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

        if (raw) {
            std::size_t kv_sep = payload.find(':');
            std::string key = (kv_sep != std::string::npos) ? payload.substr(0, kv_sep) : payload;
            std::string val = (kv_sep != std::string::npos) ? payload.substr(kv_sep + 1) : "";
            printRawRecord(msg_offset, key, val);
        } else {
            std::cout << payload << std::endl;
        }

        // Acknowledge: the next offset we want is N + 1
        if (!sendNoReply(this->server_id, "ACK:" + sub_name + ":" + std::to_string(msg_offset + 1))) {
            std::cerr << "Error: server unreachable" << std::endl;
            code = 3;
            break;
        }
    }

    // Tell the server we are leaving: it frees our name and keeps our offset
    sendNoReply(this->server_id, "DISCONNECT:" + sub_name);

    mq_close(sub_mq);
    mq_unlink(sub_ipc.c_str());
    return (code == 3) ? 3 : 0;
}

// int dispatcher(int argc, char *argv[]) {
//     std::string servid = argv[1];
//     std::string cmd = std::string(argv[2]);

//     if (cmd == "create") {
//         if (argc < 4) {
//             std::cout << "Error: Bad arguments" << std::endl;
//             std::cout << "Input example: ./client <ipc_identifier> create <topic_name>" << std::endl;
//             return 2;
//         }
//        return create(servid, argv[3]);
//     } else if (cmd == "list") {
//         return list(servid);
//     } else if (cmd == "produce") {
//         if (argc < 4) {
//             std::cout << "Error: Bad arguments" << std::endl;
//             std::cout << "Input example: ./client <ipc_identifier> produce <topic_name> [--raw] <message>" << std::endl;
//             return 2;
//         }
//         return produce(argc, argv);
//     } else if (cmd == "info") {
//         if (argc < 4) {
//             std::cerr << "Error: Bad arguments" << std::endl;
//             std::cerr << "Input example: ./client <ipc_identifier> info <subscriber_name>" << std::endl;
//             return 1;
//         }
//         if (!isValidName(argv[3])) {
//             std::cerr << "Error: invalid client name" << std::endl;
//             return 1;
//         }
//         return info(servid, argv[3]);
//     } else if (cmd == "subscribe") {
//         if (argc < 5) {
//             std::cerr << "Error: Bad arguments" << std::endl;
//             std::cerr << "Input example: ./client <ipc_identifier> subscribe <topic_name> <subscriber_name> [--prefix <prefix>] [--offset <offset>] [--raw]" << std::endl;
//             return 1;
//         }
//         return subscribe(argc, argv);
//     while (std::getline(std::cin, line)) {
//         if (line.empty())
//     while (running && std::getline(std::cin, line)) {
//         if (line.empty())
//             continue;
//         code = sendRequest("PRODUCE:" + topic_name + ":" + line, response);
//         if (code != 0)
//             return code;
//         if (hasPrefix(response, "Error:")) {
//             std::cerr << response << std::endl;
//             return 2;
//         }
//     }

//     return 0;
// }

// int Client::subscribe(const std::string&    topic_name,
//                       const std::string&    sub_name,
//                       const std::string&    prefix,
//                       std::int32_t          offset,
//                       bool                  has_offset,
//                       bool                  raw) {
//     (void)raw;


// }
