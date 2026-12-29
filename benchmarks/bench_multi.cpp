// multi: several string parameters, of mixed kinds. Every way of writing them is one that
// existing code has (const std::string&, string_view, std::string by value), set against
// StringArg in its place.
//
// Names: multi/<scenario>/<n>args/<length>/<sources>/<style>
//   scenario: read, or keep into fields: overwrite (fields updated again and again) or fresh
//   n:        2 (all arguments in registers) or 3 (a third StringArg or string_view goes on the
//             stack, see multi_sinks.hpp)
//   sources:  one name when every argument is of that source (literal, view, lvalue, rvalue,
//             as in bench_keep.cpp), else the sources in order, e.g. literal_view_lvalue
//   style:    cref, view, value, and arg (read), arg_assign and arg_take (keep): multi_sinks.hpp
// Every argument has the same length. Compare styles within one row of sources.
#include <string>
#include <type_traits>

#include "bench_common.hpp"
#include "multi_sinks.hpp"

namespace bench {
namespace {

// What a parameter needs from a caller who has a view: a std::string (const std::string& or by
// value), built from it, or the view itself (string_view or StringArg).
enum class Param { string, view };

// The sources, as a caller writes each one for each kind of parameter.
struct Literal {
    static constexpr const char* name = "literal";
    // A reference to the literal itself, so that StringArg's consteval constructor sees a literal.
    template <Length L, Param>
    static constexpr auto& get() {
        if constexpr (L == Length::short_text) {
            return BENCH_SHORT_LITERAL;
        } else {
            return BENCH_LONG_LITERAL;
        }
    }
};
struct View {
    static constexpr const char* name = "view";
    template <Length L, Param P>
    static decltype(auto) get() {
        if constexpr (P == Param::string) {
            return std::string(text_view<L>());
        } else {
            return text_view<L>();
        }
    }
};
struct Lvalue {
    static constexpr const char* name = "lvalue";
    template <Length L, Param>
    static const std::string& get() {
        return text_string<L>();
    }
};
struct Rvalue {
    static constexpr const char* name = "rvalue";
    template <Length L, Param>
    static std::string get() {
        return std::string(text_view<L>());
    }
};

template <class First, class... Rest>
std::string sources_name() {
    if constexpr ((std::is_same_v<First, Rest> && ...)) {
        return First::name;
    } else {
        return (std::string(First::name) + ... + (std::string("_") + Rest::name));
    }
}

template <class Call>
void register_read(const std::string& name, Call call) {
    register_benchmark("multi/read/" + name, [call](benchmark::State& state) { run_read(state, call); });
}

template <Length L, class... S>
void register_case(const std::string& length) {
    const std::string name = std::to_string(sizeof...(S)) + "args/" + length + "/" + sources_name<S...>();

    register_read(name + "/cref", [] { return multi_read_by_cref(1, S::template get<L, Param::string>()...); });
    register_read(name + "/view", [] { return multi_read_by_view(1, S::template get<L, Param::view>()...); });
    register_read(name + "/value", [] { return multi_read_by_value(1, S::template get<L, Param::string>()...); });
    register_read(name + "/arg", [] { return multi_read_by_arg(1, S::template get<L, Param::view>()...); });

    register_keep<StdHolder3>("multi", name + "/cref",
                              [](StdHolder3& h) { multi_keep_by_cref(h, S::template get<L, Param::string>()...); });
    register_keep<StdHolder3>("multi", name + "/view",
                              [](StdHolder3& h) { multi_keep_by_view(h, S::template get<L, Param::view>()...); });
    register_keep<StdHolder3>("multi", name + "/value",
                              [](StdHolder3& h) { multi_keep_by_value(h, S::template get<L, Param::string>()...); });
    register_keep<ZecapHolder3>("multi", name + "/arg_assign", [](ZecapHolder3& h) {
        multi_keep_by_arg_assign(h, S::template get<L, Param::view>()...);
    });
    register_keep<ZecapHolder3>("multi", name + "/arg_take", [](ZecapHolder3& h) {
        multi_keep_by_arg_take(h, S::template get<L, Param::view>()...);
    });
}

template <Length L>
void register_length(const std::string& length) {
    register_case<L, Literal, Literal>(length);
    register_case<L, View, View>(length);
    register_case<L, Lvalue, Lvalue>(length);
    register_case<L, Rvalue, Rvalue>(length);
    register_case<L, Literal, Lvalue>(length);
    register_case<L, View, Rvalue>(length);

    register_case<L, Literal, Literal, Literal>(length);
    register_case<L, View, View, View>(length);
    register_case<L, Lvalue, Lvalue, Lvalue>(length);
    register_case<L, Rvalue, Rvalue, Rvalue>(length);
    register_case<L, Literal, View, Lvalue>(length);
    register_case<L, Literal, Lvalue, Rvalue>(length);
}

[[maybe_unused]] const bool registered = [] {
    register_length<Length::short_text>("short");
    register_length<Length::long_text>("long");
    return true;
}();

} // namespace
} // namespace bench
