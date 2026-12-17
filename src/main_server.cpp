/*
    /===========================================\
    |				   Include				    |
    \===========================================/
*/

#include "server.hpp"
#include <csignal>

/*
    /===========================================\
    |				  Function				    |
    \===========================================/
*/

static void handle_sigint(int) { running = 0; }

int main()
{

    // Set a mask to catch ctrl+C sig
    struct sigaction sa{};
    sa.sa_handler = handle_sigint;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    sigaction(SIGINT, &sa, nullptr);
    sigaction(SIGTERM, &sa, nullptr);

    Server serv;

    serv.receiver();
    return serv.hasFailed() ? 1 : 0;
}
