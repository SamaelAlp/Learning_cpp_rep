#pragma once

#include "command_handler.hpp"
#include "convert.hpp"
#include "function_traits.hpp"
#include "lexer.hpp"

#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace chat {

class CommandRegistry {
public:
    template <typename F>
    void register_command(std::string name, F&& handler) {
        handlers_[name] = [this, handler = std::forward<F>(handler)]( 
            const std::vector<std::string_view>& tokens
        ) -> std::string {
            using Traits = function_traits<F>;
            return invoke_handler(handler, tokens, std::make_index_sequence<Traits::arity>{});
        };
    }

    std::string execute(std::string_view /*input*/, const std::vector<std::string_view>& tokens) {
        if (tokens.empty()) {
            return "Empty command";
        }
        std::string cmd(tokens[0]);
        auto it = handlers_.find(cmd);
        if (it == handlers_.end()) {
            return "Unknown command: " + cmd;
        }
        try {
            return it->second(tokens);
        } catch (const std::out_of_range& e) {
            return "Wrong number of arguments for command: " + cmd;
        } catch (const std::exception& e) {
            return std::string("Error: ") + e.what();
        }
    }

    bool has_command(const std::string& name) const {
        return handlers_.count(name) > 0;
    }

private:
    std::map<std::string, CommandHandler> handlers_;

    template <typename F, std::size_t... Is>
    std::string invoke_handler(F& handler, const std::vector<std::string_view>& tokens, std::index_sequence<Is...>) {
        using Traits = function_traits<F>;
        
        if (tokens.size() - 1 != Traits::arity) {
            throw std::out_of_range("Wrong number of arguments");
        }
        
        return handler(convert<typename Traits::template arg<Is>>(tokens.at(Is + 1))...);
    }
};

}