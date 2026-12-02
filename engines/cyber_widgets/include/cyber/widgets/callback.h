#pragma once

namespace cyber::widgets
{

// A non-owning, allocation-free callback: a function pointer plus a context
// pointer. Bind a member function with Callback<Args...>::Bind<&T::Method>(obj).
// The bound object must outlive the callback.
template <typename... Args>
class Callback
{
public:
    using Function = void (*)(void* user, Args... args);

    constexpr Callback() noexcept = default;
    constexpr Callback(Function function, void* user) noexcept : m_function(function), m_user(user) {}

    template <auto Method, typename T>
    [[nodiscard]] static Callback Bind(T* object) noexcept
    {
        return Callback(
            [](void* user, Args... args) { (static_cast<T*>(user)->*Method)(args...); }, object);
    }

    void operator()(Args... args) const noexcept
    {
        if (m_function != nullptr)
        {
            m_function(m_user, args...);
        }
    }

    [[nodiscard]] explicit operator bool() const noexcept
    {
        return m_function != nullptr;
    }

    [[nodiscard]] void* User() const noexcept
    {
        return m_user;
    }

private:
    Function m_function = nullptr;
    void* m_user = nullptr;
};

}  // namespace cyber::widgets
