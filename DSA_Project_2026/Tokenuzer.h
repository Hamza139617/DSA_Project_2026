#pragma once

#include <string>
#include "Foundations.h"

inline bool isTokenChar(char ch)
{
    return (ch >= 'A' && ch <= 'Z') ||
           (ch >= 'a' && ch <= 'z') ||
           (ch >= '0' && ch <= '9');
}

inline bool normalizeWord(const std::string& word, std::string& normalized)
{
    if (word.empty())
    {
        return false;
    }

    std::string result;
    for (char ch : word)
    {
        if (!isTokenChar(ch))
        {
            return false;
        }
        result += toLowerChar(ch);
    }

    normalized = result;
    return true;
}

inline DynArray<std::string> tokenize(const std::string& text)
{
    DynArray<std::string> tokens;
    std::string token;

    for (char ch : text)
    {
        if (isTokenChar(ch))
        {
            token += toLowerChar(ch);
        }
        else if (!token.empty())
        {
            tokens.push(token);
            token.clear();
        }
    }

    if (!token.empty())
    {
        tokens.push(token);
    }
    return tokens;
}
