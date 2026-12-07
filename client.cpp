/*
    /===========================================\
    |				   Include				    |
    \===========================================/
*/

#include <mqueue.h>
#include <cstring>
#include <sys/wait.h>
#include <iostream>

/*
    /===========================================\
    |				   Function				    |
    \===========================================/
*/

// Volatile var is never set in cache as it can change out of the program code range
// We use it to handle ctrl+C signal
volatile sig_atomic_t running = 1;

void handle_sigint(int) {
    running = 0;
}

void sender(std::string id) {
    mqd_t mq = mq_open(id.c_str(), O_CREAT | O_WRONLY, 0666, nullptr);
    const char* msg = "Hello via message queue!";
    mq_send(mq, msg, strlen(msg) + 1, 0);

    mq_close(mq);
}

void listen(std::string id, std::string cmd) {
    struct mq_attr attr{};
    attr.mq_maxmsg = 10;
    attr.mq_msgsize = 256;

    mqd_t mq = mq_open(id.c_str(), O_RDONLY | O_CREAT | O_EXCL, 0600, &attr);
    if (mq == (mqd_t)-1 && errno == EEXIST) { perror("mq_open"); return; }
    mq_getattr(mq, &attr);


    char* buffer = new char[attr.mq_msgsize + 1];

    ssize_t n = mq_receive(mq, buffer, attr.mq_msgsize, nullptr);
    if (n == -1) {
        perror("mq_receive");
    }
    buffer[n] = '\0';

    if (cmd == "create") {
        if (buffer == "OK") {
            std::cout << "topic created" << std::endl;
        }
    } else {
        std::cout << buffer << std::endl;
    }

    delete[] buffer;
    mq_close(mq);
    mq_unlink(id.c_str());
}

void create(std::string id, std::string name) {
    mqd_t mq = mq_open(id.c_str(), O_CREAT | O_WRONLY, 0666, nullptr);
    std::string msg = "CREATE: ";
    msg.append(name);
    mq_send(mq, msg.c_str(), strlen(msg.c_str()) + 1, 0);

    mq_close(mq);


    struct mq_attr attr{};
    attr.mq_maxmsg = 10;
    attr.mq_msgsize = 256;

    mq = mq_open(id.c_str(), O_RDONLY | O_CREAT | O_EXCL, 0600, &attr);
    if (mq == (mqd_t)-1 && errno == EEXIST) { perror("mq_open"); return; }
    mq_getattr(mq, &attr);


    char* buffer = new char[attr.mq_msgsize + 1];

    ssize_t n = mq_receive(mq, buffer, attr.mq_msgsize, nullptr);
    if (n == -1) {
        perror("mq_receive");
    }
    buffer[n] = '\0';
    if (buffer == "OK") {
        std::cout << "topic created" << std::endl;
    } else {
        std::cout << buffer << std::endl;
    }

    delete[] buffer;
    mq_close(mq);
    mq_unlink(id.c_str());
}

/*
    /===========================================\
    |				     Main  				    |
    \===========================================/
*/

int main(int argc, char* argv[]) {
    if (argc >= 3) {
        // Set a mask to catch ctrl+C sig
        struct sigaction sa{};
        sa.sa_handler = handle_sigint;
        sigemptyset(&sa.sa_mask);
        sa.sa_flags = 0;
        sigaction(SIGINT, &sa, nullptr);

        std::string servid = argv[1];
        std::string command = argv[2];
        sender(servid);
        wait(nullptr);
    }
}
