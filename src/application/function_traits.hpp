#pragma once

#include <cstddef>
#include <functional>
#include <tuple>
#include <type_traits>

namespace chat {

// Базовый шаблон (не определён)
template <typename T>
struct function_traits;

// Специализация для указателя на функцию
template <typename R, typename... Args>
struct function_traits<R(*)(Args...)> {
    static constexpr std::size_t arity = sizeof...(Args);
    using return_type = R;

    template <std::size_t N>
    using arg = typename std::tuple_element<N, std::tuple<Args...>>::type;
};

// Специализация для ссылки на функцию
template <typename R, typename... Args>
struct function_traits<R(Args...)> {
    static constexpr std::size_t arity = sizeof...(Args);
    using return_type = R;

    template <std::size_t N>
    using arg = typename std::tuple_element<N, std::tuple<Args...>>::type;
};

// Специализация для std::function
template <typename R, typename... Args>
struct function_traits<std::function<R(Args...)>> : function_traits<R(*)(Args...)> {};

// Специализация для лямбд и функторов (через operator())
template <typename T>
struct function_traits : function_traits<decltype(&T::operator())> {};

// Специализация для const operator()
template <typename C, typename R, typename... Args>
struct function_traits<R(C::*)(Args...) const> : function_traits<R(*)(Args...)> {};

// Специализация для не-const operator()
template <typename C, typename R, typename... Args>
struct function_traits<R(C::*)(Args...)> : function_traits<R(*)(Args...)> {};

} // namespace chat