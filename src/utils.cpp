/*
    /===========================================\
    |				   Include				    |
    \===========================================/
*/

#include "utils.hpp"
#include <iostream>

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