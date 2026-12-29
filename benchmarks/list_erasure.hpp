#pragma once

// list_any: a list of strings as a parameter, through type erasure. The functions under test
// are defined in list_erasure_sinks.cpp, a separate translation unit, for the same reason as in
// sinks.hpp: every call is a real call across a .cpp boundary. The other ways of writing the
// parameter are those of bench_lists.cpp, in list_sinks.hpp.
//
// Two type erasures. Each is one ordinary signature for any list the caller has:
//   any_view - std::ranges::any_view as P3411 proposes it, in its reference implementation
//              (Beman any_view 1.1.0, which CMake downloads). Every step of its iterator is an indirect call
//              that returns the next element.
//   callback - what OpenTelemetry does with attributes: one virtual call per list, which calls
//              back the callee's code for every element, an indirect call per element.
// They are measured against StringListArg (string_list_arg.hpp), which knows a closed set of
// kinds: it looks at the kind once per call, and the loop runs in the callee, with no call
// per element.
#include <cstddef>
#include <memory>
#include <ranges>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include <beman/any_view/any_view.hpp>
#include <zecap/config.hpp>

#include "list_sinks.hpp"

namespace bench {

// A list of strings read once, each element as a std::string_view: a std::vector<std::string>
// as well as a std::vector<std::string_view> or an array of them. Sized, so that a callee that
// keeps the list can reserve.
using StringAnyView =
    beman::any_view::any_view<std::string_view,
                              beman::any_view::any_view_options::input | beman::any_view::any_view_options::sized,
                              std::string_view>;

// A control for StringAnyView, not a parameter anyone would choose for a list of strings: it takes
// a range of std::string only, not of views. Its elements are references, so its iterator returns
// the next element as a pointer, in a register. StringAnyView's iterator returns
// std::optional<std::string_view>, 24 bytes, through memory: written as 8 + 8 + 1 bytes and read
// back as 16 + 8, which is two store-forwarding stalls per element.
using StringRefAnyView =
    beman::any_view::any_view<const std::string,
                              beman::any_view::any_view_options::input | beman::any_view::any_view_options::sized>;

// A non-owning reference to something callable, as std::function_ref in C++26: two pointers.
template <class Signature>
class FunctionRef;

template <class R, class... Args>
class FunctionRef<R(Args...)> {
public:
    template <class F>
        requires(!std::is_same_v<std::remove_cvref_t<F>, FunctionRef> && std::is_invocable_r_v<R, F&, Args...>)
    FunctionRef(F&& f ZECAP_LIFETIMEBOUND) noexcept
        : object_(const_cast<void*>(static_cast<const void*>(std::addressof(f)))),
          call_([](void* object, Args... args) -> R {
              return (*static_cast<std::remove_reference_t<F>*>(object))(std::forward<Args>(args)...);
          }) {}

    R operator()(Args... args) const { return call_(object_, std::forward<Args>(args)...); }

private:
    void* object_;
    R (*call_)(void*, Args...);
};

// The callee's side of the callback: a list it can only walk through.
class StringListIterable {
public:
    virtual void for_each(FunctionRef<void(std::string_view)> f) const = 0;
    virtual std::size_t size() const noexcept = 0;

protected:
    ~StringListIterable() = default;
};

// The caller's side: made at the call site, by a template, from whatever list the caller has.
template <class R>
class StringListIterableView final : public StringListIterable {
public:
    explicit StringListIterableView(const R& list ZECAP_LIFETIMEBOUND) noexcept
        : list_(&list) {}

    void for_each(FunctionRef<void(std::string_view)> f) const override {
        for (const auto& s : *list_) {
            f(std::string_view{s});
        }
    }
    std::size_t size() const noexcept override { return std::ranges::size(*list_); }

private:
    const R* list_;
};

// --- Only reading: every element is touched ---------------------------------------------------

std::size_t read_list_by_any_view(StringAnyView list);
std::size_t read_list_by_any_view_ref(StringRefAnyView list); // the control, std::string elements only
std::size_t read_list_by_callback(const StringListIterable& list);

// --- Keeping the list in a field, a std::vector<std::string>: every element copied --------------

void keep_list_by_any_view(StdListHolder& h, StringAnyView list);
void keep_list_by_callback(StdListHolder& h, const StringListIterable& list);

} // namespace bench
