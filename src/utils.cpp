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
