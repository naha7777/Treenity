/*
    /===========================================\
    |				   Include				    |
    \===========================================/
*/

#include "utils.hpp"
#include "client.hpp"

#include <string>
#include <iostream>
#include <csignal>
#include <cstdlib>

/*
    /===========================================\
    |				  Function				    |
    \===========================================/
*/

static void handle_signal(int) { running = 0; }

static int usage(const std::string &error)
{
    std::cerr << "Error: " << error << "\n"
              << "Usage:\n"
              << "  ./client <ipc_identifier> create <topic_name>\n"
              << "  ./client <ipc_identifier> list\n"
              << "  ./client <ipc_identifier> produce <topic_name> [--raw]\n"
              << "  ./client <ipc_identifier> subscribe <topic_name> "
                 "<subscriber_name>"
                 " [--prefix <prefix>] [--offset <offset>] [--raw]\n"
              << "  ./client <ipc_identifier> info <subscriber_name>"
              << std::endl;
    return 1;
}

static int parseSubscribe(Client &client, int argc, char *argv[])
{
    if (argc < 5)
        return usage("subscribe needs a topic and a subscriber name");

    std::string topic = argv[3];
    std::string name = argv[4];
    if (!isValidName(topic) || !isValidName(name))
        return usage("invalid topic or subscriber name");

    std::string prefix;
    std::int32_t offset = 0;
    bool has_offset = false;
    bool raw = false;

    for (int i = 5; i < argc; ++i)
    {
        std::string opt = argv[i];
        if (opt == "--raw")
            raw = true;
        else if (opt == "--prefix" && i + 1 < argc)
            prefix = argv[++i];
        else if (opt == "--offset" && i + 1 < argc)
        {
            char *end = nullptr;
            long value = std::strtol(argv[++i], &end, 10);
            if (*end != '\0' || value < 0 || value > INT32_MAX)
                return usage("invalid offset");
            offset = static_cast<std::int32_t>(value);
            has_offset = true;
        }
        else
            return usage("unknown or incomplete option: " + opt);
    }
    return client.subscribe(topic, name, prefix, offset, has_offset, raw);
}

int main(int argc, char *argv[])
{
    if (argc < 3)
        return usage("missing arguments");

    struct sigaction sa{};
    sa.sa_handler = handle_signal;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    sigaction(SIGINT, &sa, nullptr);
    sigaction(SIGTERM, &sa, nullptr);

    // Creating a Client opens nothing yet (the queue is created on the first
    // request)
    Client client(argv[1]);
    std::string cmd = argv[2];

    if (cmd == "create")
    {
        if (argc != 4 || !isValidName(argv[3]))
            return usage("create needs a valid topic name");
        return client.create(argv[3]);
    }
    if (cmd == "list")
    {
        if (argc != 3)
            return usage("list takes no argument");
        return client.list();
    }
    if (cmd == "produce")
    {
        if (argc < 4 || argc > 5 || !isValidName(argv[3]))
            return usage("produce needs a valid topic name");
        bool raw = false;
        if (argc == 5)
        {
            if (std::string(argv[4]) != "--raw")
                return usage("unknown option: " + std::string(argv[4]));
            raw = true;
        }
        return client.produce(argv[3], raw);
    }
    if (cmd == "subscribe")
        return parseSubscribe(client, argc, argv);
    if (cmd == "info")
    {
        if (argc != 4 || !isValidName(argv[3]))
            return usage("info needs a valid subscriber name");
        return client.info(argv[3]);
    }
    return usage("unknown command: " + cmd);
}
