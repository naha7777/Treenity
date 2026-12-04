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

void sender(std::string id) {
    mqd_t mq = mq_open(id.c_str(), O_CREAT | O_WRONLY, 0666, nullptr);
    const char* msg = "Hello via message queue!";
    mq_send(mq, msg, strlen(msg) + 1, 0);

    mq_close(mq);
}

/*
    /===========================================\
    |				     Main  				    |
    \===========================================/
*/

int main(int argc, char* argv[]) {
    if (argc >= 2) {
        sender(argv[1]);
        wait(nullptr);
    }
}
