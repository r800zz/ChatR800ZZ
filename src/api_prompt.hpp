#pragma once

#include <nlohmann/json.hpp>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace ovapi {
inline nlohmann::json chatPromptSuffix(const nlohmann::json& messages, std::size_t firstMessage){
    auto result=nlohmann::json::array();
    for(std::size_t i=0;i<messages.size();++i){
        if(i>=firstMessage||messages[i]["role"]=="system")
            result.push_back(messages[i]);
    }
    return result;
}

// Messages have been validated and end with the current user message.
template<class CountTokens>
std::size_t fitChatPrompt(nlohmann::json& messages, std::size_t limit, CountTokens countTokens){
    const auto fullCount=countTokens(messages);
    if(fullCount<=limit) return fullCount;

    std::vector<std::size_t> turnStarts{0};
    bool hasConversation=false;
    for(std::size_t i=0;i<messages.size();++i){
        const auto& role=messages[i]["role"];
        if(role=="system") continue;
        if(role=="user"&&hasConversation) turnStarts.push_back(i);
        hasConversation=true;
    }

    auto limitError=[&](std::size_t count){
        return std::invalid_argument("API messages exceed Max prompt: system and latest user message need "+
            std::to_string(count)+" tokens; limit "+std::to_string(limit));
    };
    if(turnStarts.size()==1) throw limitError(fullCount);

    std::size_t tooLong=0, fits=turnStarts.size()-1;
    auto retained=chatPromptSuffix(messages,turnStarts[fits]);
    auto count=countTokens(retained);
    if(count>limit) throw limitError(count);

    // Tokenize complete chat templates while finding a recent suffix that fits.
    while(fits-tooLong>1){
        const auto turn=tooLong+(fits-tooLong)/2;
        auto candidate=chatPromptSuffix(messages,turnStarts[turn]);
        const auto tokens=countTokens(candidate);
        if(tokens>limit){
            tooLong=turn;
        }else{
            fits=turn;
            count=tokens;
            retained=std::move(candidate);
        }
    }
    messages=std::move(retained);
    return count;
}
}
