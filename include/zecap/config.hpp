#pragma once

// ZECAP_LIFETIMEBOUND marks a parameter that the constructed object keeps referring to.
// Clang then warns, and with -Werror refuses, when the object outlives what it refers to:
//   zecap::StringArg arg{make_string()};      // a local referring to a temporary
//   return zecap::StringArg{local_buffer};    // a view of a local, returned
// The check sees one expression at a time: once the reference passes through a named variable
// (a local string_view, a pointer, a member), Clang no longer sees it, and nothing is reported.
// GCC has no such attribute and would warn about an unknown one, so there it expands to nothing.
//
// Detected here, not in CMake or Conan: the headers are compiled by the consumer's compiler, and
// only that compiler knows whether it has the attribute. A consumer who wants it off (say, for a
// false positive) defines the macro first, e.g. -DZECAP_LIFETIMEBOUND=, and this file keeps it.
#ifndef ZECAP_LIFETIMEBOUND
#    if defined(__has_cpp_attribute)
#        if __has_cpp_attribute(clang::lifetimebound)
#            define ZECAP_LIFETIMEBOUND [[clang::lifetimebound]]
#        endif
#    endif
#endif
#ifndef ZECAP_LIFETIMEBOUND
#    define ZECAP_LIFETIMEBOUND
#endif

// ZECAP_NOINLINE keeps a function out of its callers: for the rare, heavy branch of a function
// whose common branch must stay small enough to be inlined (see String::assign).
// A consumer may define it first, like ZECAP_LIFETIMEBOUND.
#ifndef ZECAP_NOINLINE
#    if defined(__has_cpp_attribute)
#        if __has_cpp_attribute(gnu::noinline)
#            define ZECAP_NOINLINE [[gnu::noinline]]
#        endif
#    endif
#endif
#ifndef ZECAP_NOINLINE
#    if defined(_MSC_VER)
#        define ZECAP_NOINLINE __declspec(noinline)
#    else
#        define ZECAP_NOINLINE
#    endif
#endif
