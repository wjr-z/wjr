#ifndef WJR_FUNCREF_CV
    #error "WJR_FUNCREF_CV must be defined"
#endif

#ifndef WJR_FUNCREF_NOEXCEPT
    #error "WJR_FUNCREF_NOEXCEPT must be defined"
#endif

namespace wjr {
template <typename Ret, typename... Args>
class function_ref<Ret(Args...) WJR_FUNCREF_CV noexcept(WJR_FUNCREF_NOEXCEPT)> {
    using Invoker = func_detail::invoker<WJR_FUNCREF_NOEXCEPT, Ret, Args...>;
    using func_ptr_t = typename Invoker::func_ptr_t;

    template <typename... Tps>
    static constexpr bool _is_invocable_using =
        std::conditional_t<WJR_FUNCREF_NOEXCEPT, std::is_nothrow_invocable_r<Ret, Tps..., Args...>,
                           std::is_invocable_r<Ret, Tps..., Args...>>::value;

    // A conversion to a reference result must not bind a temporary, even on
    // standard libraries whose is_invocable_r accepts such conversions.
    template <typename F, typename Bound>
    static constexpr bool _can_bind = [] {
        if constexpr (!_is_invocable_using<F, Bound>)
            return false;
        else if constexpr (!std::is_reference_v<Ret>)
            return true;
        else {
            using Result = std::invoke_result_t<F, Bound, Args...>;
            return std::is_reference_v<Result> &&
                   std::is_convertible_v<std::add_pointer_t<Result>, std::add_pointer_t<Ret>>;
        }
    }();

public:
    function_ref() = delete;
    function_ref(const function_ref &) = default;

    template <typename Fn>
    requires(std::is_function_v<Fn> && _is_invocable_using<Fn *>)
    function_ref(Fn *f) noexcept : m_func(Invoker::template _s_ptr<Fn *>()) {
        func_detail::init_ptr(m_ptr, f);
    }

    template <typename F, typename VT = std::remove_reference_t<F>>
    requires(!std::is_same_v<std::remove_cvref_t<F>, function_ref> &&
             !std::is_member_pointer_v<VT> && !std::is_function_v<VT> &&
             _is_invocable_using<VT WJR_FUNCREF_CV &>)
    function_ref(F &&f) noexcept : m_func(Invoker::template _s_ptr<VT WJR_FUNCREF_CV &>()) {
        func_detail::init_ptr(m_ptr, std::addressof(f));
    }

    template <auto Fn>
    requires(_is_invocable_using<decltype(Fn)>)
    function_ref(nontype_t<Fn>) noexcept
        : m_func(Invoker::template constant_thunk<Fn>()), m_ptr{} {}

    /// @brief Bind a compile-time callable to an object that outlives every invocation.
    template <auto Fn, typename U, typename T = std::remove_reference_t<U>>
    requires(std::is_lvalue_reference_v<U> && std::is_object_v<T> && !std::is_pointer_v<T> &&
             _can_bind<decltype((Fn)), T WJR_FUNCREF_CV &>)
    function_ref(nontype_t<Fn>, U &&obj) noexcept
        : m_func(Invoker::template constant_thunk<Fn, T WJR_FUNCREF_CV &>()),
          m_ptr{std::addressof(obj)} {}

    /// @brief Bind an object pointer by value. Member pointers require a non-null object.
    template <auto Fn, typename T>
    requires(std::is_object_v<T> && _can_bind<decltype((Fn)), T WJR_FUNCREF_CV *>)
    function_ref(nontype_t<Fn>, T *obj) noexcept
        : m_func(Invoker::template constant_thunk<Fn, T WJR_FUNCREF_CV *>()), m_ptr{obj} {}

    template <typename Tp>
    requires(!std::is_same_v<Tp, function_ref> && !std::is_pointer_v<Tp>)
    function_ref &operator=(Tp) = delete;

    Ret operator()(Args... args) const noexcept(WJR_FUNCREF_NOEXCEPT) {
        using thunk_ptr_t = typename Invoker::template thunk_ptr_t<Args...>;
        return reinterpret_cast<thunk_ptr_t>(m_func)(m_ptr, std::forward<Args>(args)...);
    }

private:
    func_ptr_t m_func;
    func_detail::Ptr m_ptr;
};
} // namespace wjr

#undef WJR_FUNCREF_CV
#undef WJR_FUNCREF_NOEXCEPT