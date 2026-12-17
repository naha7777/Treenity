/*
    /===========================================\
    |				   Include				    |
    \===========================================/
*/

#include "utils.hpp"
#include <iostream>
#include <cerrno>
#include <climits>
#include <cstdlib>
#include <mqueue.h>
#include <fcntl.h>
#include <ctime>

/*
    /===========================================\
    |				  Function				    |
    \===========================================/
*/

bool hasPrefix(std::string str, std::string prefix) {
    int found = str.find(prefix);
    if (found != 0) {
        return false;
    }
    return true;
}

void trimPrefix(std::string &str, std::string prefix) {
    size_t i = prefix.length();
    std::string res = "";
    for (;i<str.length(); i++)
        res += str[i];
    str = res;
}

bool isValidName(const std::string &name) {
    if (name.empty() || name.size() > 32)
        return false;
    for (char ch : name) {
        bool ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z')
               || (ch >= '0' && ch <= '9') || ch == '_' || ch == '.' || ch == '-';
        if (!ok)
            return false;
    }
    return true;
}

bool parseInt32(const std::string &str, std::int32_t &out) {
    if (str.empty())
        return false;
    // std::stol accepts spaces, '+' and stops at the first bad character ("12abc" -> 12).
    // We check ourselves: an optional '-' followed by digits only.
    std::size_t i = (str[0] == '-') ? 1 : 0;
    if (i == str.size())
        return false; // only a "-"
    for (; i < str.size(); i++) {
        if (str[i] < '0' || str[i] > '9')
            return false;
    }
    errno = 0;
    long value = std::strtol(str.c_str(), nullptr, 10);
    if (errno == ERANGE || value < INT32_MIN || value > INT32_MAX)
        return false; // too big for 32 bits
    out = static_cast<std::int32_t>(value);
    return true;
}

// Send `msg` (with its '\0') on the client's private reply queue.
// Silent if the client already left. Timed send: a client that timed out and
// never reads its queue must not block the whole server.
void reply(const std::string& reply_id, const std::string& msg) {
    mqd_t mq = mq_open(reply_id.c_str(), O_WRONLY);
    if (mq == (mqd_t)-1)
        return;
    struct timespec ts{};
    clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_sec += 1;
    mq_timedsend(mq, msg.c_str(), msg.size() + 1, 0, &ts);
    mq_close(mq);
}
