#ifndef WJR_MACROS_REGISTER_HPP__
#define WJR_MACROS_REGISTER_HPP__

#include <type_traits>

#include <wjr/preprocessor/preview.hpp>

// a, b, c -> typename a, typename b, typename c
#define WJR_REGISTER_TYPENAMES(...)                                                                \
    WJR_PP_QUEUE_TRANSFORM((__VA_ARGS__), WJR_REGISTER_TYPENAMES_CALLER)
#define WJR_REGISTER_TYPENAMES_CALLER(x) typename x

// Keep decltype in the immediate substitution context. A requires-expression in
// the base list mishandles private members on GCC 12 and empty folds on MSVC 19.42.
#define WJR_REGISTER_HAS_TYPE(NAME, HAS_EXPR, ...)                                                 \
    template <typename Enable, typename... Args>                                                   \
    struct _has_##NAME : std::false_type {};                                                       \
    template <__VA_OPT__(WJR_PP_QUEUE_EXPAND(WJR_REGISTER_TYPENAMES(__VA_ARGS__)), )               \
                  typename... Args>                                                                \
    struct _has_##NAME<std::void_t<decltype(HAS_EXPR)>, __VA_OPT__(__VA_ARGS__, ) Args...>         \
        : std::true_type {};                                                                       \
    template <__VA_OPT__(WJR_PP_QUEUE_EXPAND(WJR_REGISTER_TYPENAMES(__VA_ARGS__)), )               \
                  typename... Args>                                                                \
    struct has_##NAME : _has_##NAME<void, __VA_OPT__(__VA_ARGS__, ) Args...> {};                   \
    template <__VA_OPT__(WJR_PP_QUEUE_EXPAND(WJR_REGISTER_TYPENAMES(__VA_ARGS__)), )               \
                  typename... Args>                                                                \
    constexpr bool has_##NAME##_v = has_##NAME<__VA_OPT__(__VA_ARGS__, ) Args...>::value

namespace wjr::detail {
// used for SFINAE
constexpr static void allow_true_type(std::true_type) noexcept {}
constexpr static void allow_false_type(std::false_type) noexcept {}
} // namespace wjr::detail

#endif // WJR_MACROS_REGISTER_HPP__