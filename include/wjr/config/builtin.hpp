#ifndef WJR_CONFIG_BUILTIN_HPP__
#define WJR_CONFIG_BUILTIN_HPP__

#if defined(__cpp_char8_t)
    #define WJR_CHAR8_T
#endif // __cpp_char8_t

#define WJR_LINE __LINE__
#define WJR_FILE __FILE__

// Adapted from Boost.Assert's BOOST_CURRENT_FUNCTION.
// clang-cl supports __PRETTY_FUNCTION__ without defining __GNUC__.
#if defined(__GNUC__) || defined(__clang__)
    #define WJR_CURRENT_FUNCTION __PRETTY_FUNCTION__
#elif defined(__FUNCSIG__)
    #define WJR_CURRENT_FUNCTION __FUNCSIG__
#else
    #define WJR_CURRENT_FUNCTION __func__
#endif

#endif // WJR_CONFIG_BUILTIN_HPP__