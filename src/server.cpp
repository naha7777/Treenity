/*
    /===========================================\
    |				   Include				    |
    \===========================================/
*/

#include "topic.hpp"
#include "subscriber.hpp"
#include "utils.hpp"
#include "server.hpp"
#include "protocol.hpp"

#include <iostream>
#include <mqueue.h>
#include <csignal>
#include <cstdio>
#include <cerrno>
#include <vector>
#include <string>
#include <cstring>
#include <ctime>
#include <cctype>
#include <cstdlib>
#include <fcntl.h>
#include <signal.h>

/*
    /===========================================\
    |				  Function				    |
    \===========================================/
*/

// Volatile var is never set in cache as it can change out of the program code range
// We use it to handle ctrl+C signal
volatile sig_atomic_t running = 1;

Server::Server()
    :   queue_name("/queue_" + std::to_string(getpid())),
        main_mq((mqd_t)-1) {}

Server::~Server() {
    {
        std::lock_guard<std::mutex> lock(topics_mtx);
        topics.clear();
    }
    if (main_mq != (mqd_t)-1) {
        mq_close(main_mq);
        mq_unlink(queue_name.c_str());
        main_mq = (mqd_t)-1;
    }
}

// Init and listen the POSIX queue
void Server::receiver(){
    struct mq_attr attr{};
    attr.mq_maxmsg = QUEUE_MAXMSG;
    attr.mq_msgsize = QUEUE_MSGSIZE;

    // Permission is 0600 so only user can read and write as it is a private
    // server
    mqd_t mq = mq_open(queue_name.c_str(), O_RDONLY | O_CREAT | O_EXCL, 0600, &attr);
    if (mq == (mqd_t)-1) {
        perror("mq_open");
        failed = true;
        return;
    }
    mq_getattr(mq, &attr);

    std::cout << queue_name.c_str() << std::endl;

    char *buffer = new char[attr.mq_msgsize + 1];

    // Listening loop, added a timeout to prevent getting stuck if a signal
    // arrives between `while(running)` and `mq_receive`
    while (running)
    {
        struct timespec timeout{};
        clock_gettime(CLOCK_REALTIME, &timeout);
        timeout.tv_sec += 1;

        ssize_t n =
            mq_timedreceive(mq, buffer, attr.mq_msgsize, nullptr, &timeout);
        if (n == -1)
        {
            if (errno == EINTR || errno == ETIMEDOUT)
                continue;
            perror("mq_timedreceive");
            break;
        }
        std::string content(buffer, n);
        dispatcher(content);
    }

    // Closing on sig catch, properly closing resources on stderr
    std::cerr << "Clean stop..." << std::endl;
    shutdownConsumers(mq, buffer, attr.mq_msgsize);
    delete[] buffer;
    mq_close(mq);
    mq_unlink(queue_name.c_str());
    main_mq = (mqd_t)-1;
}

std::size_t Server::connectedCount() {
    std::size_t n = 0;
    std::lock_guard<std::mutex> lock(clients_mtx);
    clients.forEach([&n](const Subscriber& s) { if (s.isConnected()) n++; });
    return n;
}

// Subject VI.8: on SIGINT/SIGTERM, tell every consumer to leave (a plain
// close() would not wake up a consumer blocked on its queue), then wait for
// their ACK/DISCONNECT. After SHUTDOWN_WAIT_SEC seconds we stop waiting.
void Server::shutdownConsumers(mqd_t mq, char *buffer, std::size_t size)
{
    std::vector<std::string> ipcs;
    {
        std::lock_guard<std::mutex> lock(clients_mtx);
        clients.forEach([&ipcs](const Subscriber &s) {
                if (s.isConnected())
                    ipcs.push_back(s.getIpcPath());
            });
    }
    for (const std::string &ipc : ipcs)
    {
        mqd_t q = mq_open(ipc.c_str(), O_WRONLY);
        if (q == (mqd_t)-1)
            continue;
        struct timespec ts{};
        clock_gettime(CLOCK_REALTIME, &ts);
        ts.tv_sec += 1;
        mq_timedsend(q, SHUTDOWN_SENTINEL, std::strlen(SHUTDOWN_SENTINEL) + 1,
                     0, &ts);
        mq_close(q);
    }

    struct timespec limit{};
    clock_gettime(CLOCK_REALTIME, &limit);
    limit.tv_sec += SHUTDOWN_WAIT_SEC;

    while (connectedCount() > 0)
    {
        struct timespec now{};
        clock_gettime(CLOCK_REALTIME, &now);
        if (now.tv_sec > limit.tv_sec ||
            (now.tv_sec == limit.tv_sec && now.tv_nsec >= limit.tv_nsec))
            break;
        struct timespec wait = now;
        wait.tv_nsec += 100 * 1000 * 1000; // 100 ms
        if (wait.tv_nsec >= 1000000000L)
        {
            wait.tv_sec++;
            wait.tv_nsec -= 1000000000L;
        }

        ssize_t n = mq_timedreceive(mq, buffer, size, nullptr, &wait);
        if (n <= 0)
            continue;
        std::string cmd(buffer, n);
        // only the end of the conversation: no new work during the shutdown
        if (hasPrefix(cmd, "ACK:") || hasPrefix(cmd, "DISCONNECT:"))
            dispatcher(cmd);
    }
}

// // Answer to the client call with the proper function
void Server::dispatcher(const std::string &cmd)
{
    // There is no easy switch case for string, so let's else if
    if (hasPrefix(cmd, "CREATE:"))
        Server::createTopic(cmd);
    else if (hasPrefix(cmd, "LIST"))
        Server::listTopic(cmd);
    else if (hasPrefix(cmd, "INFO:"))
        Server::infoClient(cmd);
    else if (hasPrefix(cmd, "PRODUCE_CHECK:"))
        Server::produceCheck(cmd);
    else if (hasPrefix(cmd, "PRODUCE:"))
        Server::produceMsg(cmd);
    else if (hasPrefix(cmd, "PRODUCE_RAW:"))
        Server::produceRawMsg(cmd);
    else if (hasPrefix(cmd, "SUBSCRIBE:"))
        Server::handleSubscribe(cmd);
    else if (hasPrefix(cmd, "ACK:"))
        Server::ackOffset(cmd);
    else if (hasPrefix(cmd, "DISCONNECT:"))
        Server::disconnectClient(cmd);
}

// Format : ACK:<client_id>:<next_offset>   (no reply, the client does not wait)
void Server::ackOffset(std::string content)
{
    // mq messages may carry a trailing '\0', remove it before parsing the number
    while (!content.empty() && content.back() == '\0')
        content.pop_back();

    trimPrefix(content, "ACK:");

    std::size_t sep = content.rfind(':');
    if (sep == std::string::npos)
        return;

    std::string client_id = content.substr(0, sep);
    std::int32_t next_offset = 0;
    if (!parseInt32(content.substr(sep + 1), next_offset) || next_offset < 0)
        return;

    std::lock_guard<std::mutex> lock(clients_mtx);
    Subscriber* sub = clients.find(client_id);
    if (sub != nullptr && sub->isConnected())
        sub->commitOffset(next_offset);
}

// Format : DISCONNECT:<client_id>   (no reply, the client does not wait)
// The subscriber stays in the hashmap (its offset is kept for a later
// reconnection) but is marked disconnected and removed from the topic's tree.
void Server::disconnectClient(std::string content)
{
    while (!content.empty() && content.back() == '\0')
        content.pop_back();

    trimPrefix(content, "DISCONNECT:");

    std::string topic_name;
    std::string prefix;
    {
        std::lock_guard<std::mutex> lock(clients_mtx);
        Subscriber* sub = clients.find(content);
        if (sub == nullptr || !sub->isConnected())
            return;
        topic_name = sub->getTopicName();
        prefix     = sub->getPrefix();
        sub->disconnect();
    }

    // clients_mtx is released: never hold it while locking a topic
    Topic* topic = getTopic(topic_name);
    if (topic != nullptr)
        topic->unsubscribe(prefix, content);
}

void Server::infoClient(std::string content)
{
    trimPrefix(content, "INFO:");

    std::size_t sep = content.rfind(':');
    if (sep == std::string::npos)
        return;

    std::string reply_id = content.substr(sep + 1);
    std::string name = content.substr(0, sep);

    std::string answer;
    {
        std::lock_guard<std::mutex> lock(clients_mtx);
        const Subscriber* sub = clients.find(name);
        answer = (sub == nullptr) ? "Error: CLIENT_NOT_FOUND" : sub->toJson();
    }
    reply(reply_id, answer);
}

void Server::createTopic(std::string content)
{
    trimPrefix(content, "CREATE:");

    std::size_t sep = content.rfind(':');
    if (sep == std::string::npos)
        return;

    std::string reply_id = content.substr(sep + 1);
    std::string name = content.substr(0, sep);

    std::string msg;
    if (getTopic(name) != nullptr)
        msg = "Error: TOPIC_EXISTS";
    else {
        addTopic(name);
        msg = "OK";
    }

    reply(reply_id, msg);
}

void Server::listTopic(std::string content) {
    std::size_t sep = content.rfind(':');
    if (sep == std::string::npos)
        return;
    std::string reply_id = content.substr(sep + 1);

    std::string msg;
    {
        std::lock_guard<std::mutex> lock(topics_mtx);
        for (std::size_t i = 0; i < topics.size(); ++i) {
            if (i > 0)
                msg += ",";
            msg += topics[i]->getName();
        }
    }

    reply(reply_id, msg);
}

// Format : PRODUCE_CHECK:<topic>:<reply queue>
// Sent by a producer BEFORE it reads its input: the server is the one that knows
// the topics, so it decides. This way a topic that does not exist is detected
// even if the producer has nothing to send.
void Server::produceCheck(std::string content)
{
    trimPrefix(content, "PRODUCE_CHECK:");

    std::size_t sep = content.rfind(':');
    if (sep == std::string::npos)
        return; // nobody to answer to

    std::string reply_id = content.substr(sep + 1);
    std::string topic_name = content.substr(0, sep);

    if (getTopic(topic_name) == nullptr)
        reply(reply_id, "Error: Topic does not exist");
    else
        reply(reply_id, "OK");
}

void Server::produceMsg(std::string content) {
    // Parsing. The client sends : PRODUCE:<topic>:<key>:<body>:<reply queue>
    //   - the reply queue is after the LAST ':' (a queue name never contains ':')
    //   - the topic name ends at the FIRST ':' of what is left
    //   - the message (key:body) is everything between the topic and the reply queue.
    //     It can contain ':' itself (ex: a JSON body).
    // We cut the reply queue first, then the topic: no length to calculate.
    trimPrefix(content, "PRODUCE:");

    std::size_t idPos = content.rfind(':');
    if (idPos == std::string::npos) {
        std::cerr << "Error: Can't find respond queue" << std::endl;
        return; // nobody to answer to
    }
    std::string id = content.substr(idPos + 1);
    std::string rest = content.substr(0, idPos); // <topic>:<key>:<body>

    std::size_t topicEnd = rest.find(':');
    std::string topicName = rest.substr(0, topicEnd); // no ':' at all -> the whole text
    std::string payload = (topicEnd == std::string::npos) ? "" : rest.substr(topicEnd + 1);

    Topic* topic = this->getTopic(topicName);

    // Generate message
    std::string msg = "";
    if (topic == nullptr)
        msg += "Error: Topic does not exist";
    else if (payload.find(":") == std::string::npos)
        msg += "Error: Message must be sent with key:body format";
    else {
        // The topic thread stores the message, gives it its offset and delivers it
        std::size_t cut = payload.find(':');
        topic->enqueueMessage(payload.substr(0, cut), payload.substr(cut + 1));
        msg += "OK";
    }

    // Response
    mqd_t mq = mq_open(id.c_str(), O_WRONLY);
    if (mq == (mqd_t)-1) {
        perror("mq_open reply");
        return;
    }
    if (mq_send(mq, msg.c_str(), msg.size() + 1, 0) == -1)
        perror("mq_send reply");
    mq_close(mq);
}

void Server::produceRawMsg(std::string content) {
    // Parsing
    trimPrefix(content, "PRODUCE_RAW:");

    size_t topicEnd = content.find(':');
    size_t cidPos = content.rfind(':');
    if (topicEnd == std::string::npos || cidPos <= topicEnd) {
        std::cerr << "Error: Can't find respond queue" << std::endl;
        return;
    }

    std::string topicName = content.substr(0, topicEnd);
    std::string payload = content.substr(topicEnd + 1, cidPos - topicEnd - 1);
    std::string id = content.substr(cidPos + 1);

    Topic* topic = this->getTopic(topicName);

    // Generate Msg
    std::string msg = "";
    if (topic == nullptr)
        msg += "Error: Topic does not exist";
    else if (payload.size() < 4)
        msg = "Error: Message is truncated";
    else {
        int32_t ks, vs;
        memcpy(&ks, payload.data(), 4);

        if (ks < 0 || payload.size() < 4u + ks + 4)
            msg = "Error: Invalid key size";
        else {
            std::string key(payload.data() + 4, ks);
            memcpy(&vs, payload.data() + 4 + ks, 4);

            if (vs < 0 || payload.size() < 4u + ks + 4 + vs)
                msg = "Error: Invalid body size";
            else if (static_cast<std::size_t>(ks) + vs > MAX_KEY_BODY)
                msg = "Error: Message too long (1024 bytes max for key + body)";
            else {
                std::string value(payload.data() + 8 + ks, vs);
                topic->enqueueMessage(key, value);
                msg = "OK";
            }
        }
    }

    // Response
    mqd_t mq = mq_open(id.c_str(), O_WRONLY);
    if (mq == (mqd_t)-1) {
        perror("mq_open reply");
        return;
    }
    if (mq_send(mq, msg.data(), msg.size(), 0) == -1)
        perror("mq_send reply");
    mq_close(mq);
}

// A consumer killed without DISCONNECT (kill -9, crash) stays "connected" in the
// table, and nobody could use its name again. The queue of a consumer is named
// "/queue_<pid>_sub": the pid tells us whether the process still exists.
// If we can't read the pid, we assume the consumer is alive (safer: we refuse a
// duplicate instead of stealing the name of a live consumer).
static bool consumerAlive(const std::string& ipc) {
    const std::string head = "/queue_";
    if (ipc.compare(0, head.size(), head) != 0)
        return true;

    std::size_t end = head.size();
    while (end < ipc.size() && std::isdigit(static_cast<unsigned char>(ipc[end])))
        end++;
    if (end == head.size())
        return true;

    long pid = std::strtol(ipc.substr(head.size(), end - head.size()).c_str(), nullptr, 10);
    if (pid <= 0)
        return true;

    // kill(pid, 0) sends no signal: it only tells whether the process exists.
    // ESRCH = no such process. (EPERM would mean it exists but is not ours: alive.)
    return !(kill(static_cast<pid_t>(pid), 0) == -1 && errno == ESRCH);
}

void Server::handleSubscribe(std::string content) {
    trimPrefix(content, "SUBSCRIBE:");

    // Format : <topic>:<client_id>:<prefix>:<has_offset>:<offset>:<consumer_ipc>:<reply_mq>
    std::size_t p7 = content.rfind(':');
    if (p7 == std::string::npos)
        return;
    std::string reply_id = content.substr(p7 + 1);
    std::string rest = content.substr(0, p7);

    std::size_t p6 = rest.rfind(':');
    if (p6 == std::string::npos)
        return;
    std::string consumer_ipc = rest.substr(p6 + 1);
    rest = rest.substr(0, p6);

    std::size_t p5 = rest.rfind(':');
    if (p5 == std::string::npos)
        return;
    // std::stol would throw on a bad number and kill the whole server: we check it
    std::int32_t custom_offset = 0;
    if (!parseInt32(rest.substr(p5 + 1), custom_offset) || custom_offset < 0) {
        reply(reply_id, "Error: Invalid offset");
        return;
    }
    rest = rest.substr(0, p5);

    std::size_t p4 = rest.rfind(':');
    if (p4 == std::string::npos)
        return;
    bool has_custom_offset = (rest.substr(p4 + 1) == "1");
    rest = rest.substr(0, p4);

    std::size_t p1 = rest.find(':');
    std::size_t p2 = (p1 == std::string::npos) ? std::string::npos : rest.find(':', p1 + 1);
    if (p1 == std::string::npos || p2 == std::string::npos) {
        reply(reply_id, "Error: Invalid subscribe format");
        return;
    }

    std::string topic_name = rest.substr(0, p1);
    std::string client_id  = rest.substr(p1 + 1, p2 - p1 - 1);
    std::string prefix     = rest.substr(p2 + 1);

    Topic* topic = getTopic(topic_name);
    if (topic == nullptr) {
        reply(reply_id, "Error: Topic does not exist");
        return;
    }

    std::int32_t start_offset = has_custom_offset ? custom_offset : 0;
    std::string old_topic_name;
    std::string old_prefix;

    {
        std::lock_guard<std::mutex> lock(clients_mtx);
        Subscriber* existing = clients.find(client_id);
        if (existing != nullptr) {
            if (existing->isConnected()) {
                // The name is used by a consumer that is really running: refuse.
                if (consumerAlive(existing->getIpcPath())) {
                    reply(reply_id, "Error: Duplicate client name");
                    return;
                }
                // Its process is gone (killed without DISCONNECT): we take over the
                // name and clean what it left behind (its queue stays in /dev/mqueue).
                if (existing->getIpcPath() != consumer_ipc)
                    mq_unlink(existing->getIpcPath().c_str());
            }
            // remember the old registration, reconnect() overwrites it
            old_topic_name = existing->getTopicName();
            old_prefix     = existing->getPrefix();
            existing->reconnect(topic_name, consumer_ipc, prefix, has_custom_offset, custom_offset);
            start_offset = existing->getOffset();
        } else {
            Subscriber sub(client_id, topic_name, consumer_ipc, prefix, start_offset);
            if (!clients.insert(sub)) {
                reply(reply_id, "Error: Failed to register client");
                return;
            }
        }
    }

    // clients_mtx is released: never hold it while locking a topic
    if (!old_topic_name.empty()) {
        Topic* old_topic = getTopic(old_topic_name);
        if (old_topic != nullptr)
            old_topic->unsubscribe(old_prefix, client_id);
    }

    reply(reply_id, "OK");
    topic->enqueueSubscribe(prefix, client_id, start_offset, consumer_ipc);
}

Topic* Server::getTopic(const std::string& name) {
    std::lock_guard<std::mutex> lock(topics_mtx);
    for (std::unique_ptr<Topic>& t : topics) {
        if (t->getName() == name)
            return t.get();
    }
    return nullptr;
}

void Server::addTopic(const std::string& name) {
    std::lock_guard<std::mutex> lock(topics_mtx);
    topics.push_back(std::make_unique<Topic>(name, &clients, &clients_mtx));
}
