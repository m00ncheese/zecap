![Zecap Logo](images/zecap_150.png)

# zecap

[Russian version](README.ru.md)

Zecap is a research project on choosing the type of a string parameter of a C++ function. Every
standard signature has cases where it makes an extra copy or an extra `malloc`. The project tested
whether one non-template parameter type can be no worse than the ordinary signatures in every case, and
clearly better where they copy unnecessarily.

The results in brief. A prototype of such a type (`zecap::StringArg`) was implemented and measured.
Where ordinary signatures copy, it wins, but in the most common cases it is slower: up to 39% when
keeping a string, up to 75% when reading it. Its advantage is not speed but one signature that does not have to change when the function starts keeping the string. For a single string, choosing the right standard type works better than a new
type; the rules for that choice are one of the project's results (section 7). For **lists** of strings
the problem is more significant: ordinary signatures are several times slower. A standard solution
already exists for it as well: `std::ranges::any_view` from P3411R7 [[30]](#ref-30), voted
into C++29 in November 2026. The comparison showed that its current cost is mostly the cost of the
implementation, not of the idea. So further work on lists of strings should be done within
`any_view`, not in a custom type.

The repository contains the prototype, its tests, the benchmarks the conclusions are based on, and the
build setup.

## Contents

1. [The problem](#1-the-problem)
2. [What is already known: sources and approaches](#2-what-is-already-known-sources-and-approaches)
3. [The hypothesis and what was built](#3-the-hypothesis-and-what-was-built)
4. [How it was measured, and why this way](#4-how-it-was-measured-and-why-this-way)
5. [A single string: what the measurements showed](#5-a-single-string-what-the-measurements-showed)
6. [A list of strings: where the problem is significant](#6-a-list-of-strings-where-the-problem-is-significant)
7. [Recommendations: which parameter type to use when](#7-recommendations-which-parameter-type-to-use-when)
8. [Directions dropped, and why](#8-directions-dropped-and-why)
9. [Conclusion](#9-conclusion)
10. [Repository, build, benchmarks](#10-repository-build-benchmarks)
11. [Sources](#11-sources)
12. [Authorship](#12-authorship)

## 1. The problem

Take an ordinary class and a method that sets a name:

```cpp
class User {
public:
    void set_name(??? name);
private:
    std::string name_;
};

user.set_name("guest");             // a literal
user.set_name(name);                // a std::string that stays with the caller
user.set_name(make_name());         // a temporary std::string not needed afterwards
user.set_name(message.field(3));    // a string_view into the buffer of a message received over the network
```

What type goes in place of `???`? Each option is optimal for some calls and suboptimal for others.

- **`std::string_view`.** The literal and the message slice are passed without a copy: a pointer and a length. But
  the function can no longer take the temporary string from `make_name()` for itself: it only has a
  view, so it must copy a string it could have moved.
- **`std::string` by value, then `std::move` into the field.** The temporary is moved, which is cheap.
  But if the function only reads the string (checks it, say), the literal and the message slice are
  converted to a `std::string` unnecessarily, and for a long string that is a `malloc`.
- **`const std::string&`.** Costs nothing if the caller already has a `std::string`. But a literal or a
  `string_view` fits this signature only through a temporary `std::string`, built on every call. And
  the function cannot move a temporary: the reference is const.
- **Four overloads** (`const char*`, `string_view`, `const std::string&`, `std::string&&`) are optimal
  in every case. But that is four functions per parameter: a constructor with three string fields has
  4^3 = 64 combinations, and even two overloads per parameter (`const std::string&` and `std::string&&`)
  give 2^3 = 8. This growth in overloads is analyzed in detail in Josuttis's CppCon 2017 talk
  [[5]](#ref-5).
- **A template, `template <class S> void set_name(S&& s)`**, is also optimal in every case, and the
  compiler writes the overloads. But the code has to move into a header, the function cannot be virtual or sit
  behind a library boundary, and compile time and code size grow.

There is a second, less visible problem. The choice of type fixes an implementation detail in the
interface: whether the function reads the string or keeps it. If the implementation later starts
keeping a string it used to only read, the right signature changes, and the change affects every
caller. So in practice owning types are chosen as a precaution: when an interface is designed, object
lifetimes are not yet known, and `std::string` everywhere seems safer. Hence the widespread `const std::string&` and `const std::vector<std::string>&`.

This is not only about a contract changing over time. When a function starts owning a string, that
usually changes the design too, and the signature is the least of it. More important are the cases
where reading or keeping is decided at run time, by the data: a cache keeps only a miss, a setter skips
a value equal to the current one. And a layer in the middle just passes the string on, without knowing
what will be done with it further down. For such functions no signature is right for every call, and
no change of contract fixes that.

For a **list of strings** the same problem costs considerably more. A function
`void set_tags(const std::vector<std::string>& tags)` called as `set_tags({"red", "green", ...})`
builds the vector and every string in it on every call: for 8 strings that is 63-243 ns and up to 17
`malloc`. To read those strings, the function itself would need 11-12 ns.

## 2. What is already known: sources and approaches

Existing solutions were reviewed before development started. The review is not exhaustive; it
identified four approaches and several ready-made components.

**A rule for choosing the signature.** Abseil (tips #1, #117, #234 [[1]](#ref-1) [[2]](#ref-2) [[3]](#ref-3)) and Raymond Chen [[4]](#ref-4) give a simple
rule: to read, `string_view`; to keep, `std::string` by value and `std::move` into the field. The rule
works, but it does not remove the problem, it only fixes its cost: commenters on Chen's article point
out that by value cannot reuse the buffer of a field that is overwritten. And the rule still requires
deciding in the interface whether the function will keep the string.

**Changing the language.** Herb Sutter, in P0708 and in the experimental cpp2 [[6]](#ref-6), proposes that a function
declare its intent (`in`, `inout`, `move`, `forward`) and the compiler choose how to pass. P2668 [[7]](#ref-7) is a
more general mechanism. None of it made it into the standard. And even there, the choice between "I'll
read it" (`in`) and "I'll take it" (`move`) is made in the interface, so the second problem remains.

**A type used only as a parameter.** `llvm::Twine` [[8]](#ref-8) is passed only as `const Twine&` and must not
be stored, because it holds pointers to the caller's temporaries. LLVM has applied that rule for many
years, so the "parameter only" restriction is workable in a large codebase. Qt 6
`QAnyStringView` [[9]](#ref-9) takes a string of any kind through one signature, but keeping it via `toString()` always copies: it does not move a
temporary.

**A string that either refers to a literal or owns.** Qt `QStringLiteral` [[10]](#ref-10) builds a `QString` from a
literal without allocation; Rust has `Cow<'static, str>` [[11]](#ref-11) and hipstr [[12]](#ref-12); C++ has the small,
unmaintained libraries const_string [[13]](#ref-13) and lite_str [[14]](#ref-14). The C++ library Str [[15]](#ref-15)
has a non-owning mode for literals, without reference counting.

Two conclusions follow from the review. First, Qt, Rust and LLVM independently arrived at the same
pair: one type to pass a parameter, and one type to keep it that can refer to a literal without a copy. This suggests the problem
is real. Second, no C++ library was found in which one non-template parameter type carries both
"this is a literal" and "this is a temporary" through several layers, reliably tells a literal from a
local array, and proves its gain with measurements. It was unclear why: either no such library had been
built, or the gain is too small. Only measurement could answer that.

Even before measuring, though, the expected gain was moderate. `std::string` keeps a short string
without `malloc` anyway; long literals are rarely kept; moving a temporary through several layers is
mostly a cold path. The main expected benefit was not speed but a signature that does not have to
change when the function starts keeping the string.

**Zero-copy.** The project's name refers to zero-copy, so what zero-copy requires was examined
separately. A parameter type by itself gives not zero copies but the minimum: if the caller keeps the string, the
function needs its own copy. Full zero-copy is based on an ownership model: either every string lives no
longer than an arena or a message, or a string is a slice of a shared, reference-counted buffer. The main
divergence is slices of a buffer after a message or a file is parsed, and in programs that mostly parse
their input that is most strings: when keeping, the parameter type copies them once, where zero-copy would do without a copy by
incrementing a counter or relying on the arena's lifetime. So zero-copy is a matter of the ownership
model, and the parameter type is only a convenient layer on top of it. Both models have mature
implementations: `std::pmr` [[16]](#ref-16), protobuf Arena (with `string_type = VIEW`) [[17]](#ref-17), simdjson [[18]](#ref-18),
ClickHouse `Arena` [[19]](#ref-19), Cap'n Proto [[20]](#ref-20), `folly::IOBuf` [[21]](#ref-21), bRPC [[22]](#ref-22), Seastar [[23]](#ref-23), Rust `bytes::Bytes` [[24]](#ref-24). Another implementation
is not needed. The project chose the first model: within the handling of a message, strings are
`string_view`s into the buffer, zero copies; when they outlive the message, one copy. The choice rests
on the assumption that what is kept for long is mostly short strings, which `std::string` holds inside
itself without `malloc`; long strings are most often error messages, a cold path; and a logger (Quill
[[25]](#ref-25), for example) copies its arguments into its queue anyway.

**Lists of strings.** For reading only there is `llvm::ArrayRef<llvm::StringRef>` [[26]](#ref-26): it takes a vector,
an array and a braced list, but cannot keep anything. `std::span` from a braced list (P2447 [[27]](#ref-27)) was
accepted for C++26, and in March 2026 LEWG voted to remove it again (P4144 [[28]](#ref-28)): the new constructor
silently changes the meaning of existing code. OpenTelemetry passes key-value pairs through a callback
(`KeyValueIterable` [[29]](#ref-29)), and P3411 [[30]](#ref-30) proposes `std::ranges::any_view` for any range. C++23 already has one
non-template signature for a list: `std::generator<std::string_view>` [[35]](#ref-35). But it takes a
coroutine, not a container: the caller has to write one, and every call allocates its frame.

**What is changing in the standard.** There are two reasons why a parameter is written as
`const std::string&` rather than `std::string_view` even when the function only reads the string. The
first is that the function passes the string on to a C API that needs `c_str()`, that is, a terminating
null, and `string_view` does not guarantee one. P3655 [[33]](#ref-33) removes it: `std::cstring_view`, a
view guaranteed to end in a null, aimed at C++29. The second is concatenation: before C++26, `str + sv`
did not compile, and the view had to be turned into a `std::string` first. P2591 [[34]](#ref-34) added
that `operator+` in C++26. Two more C++26 changes remove copies where the string is kept: P2363
[[36]](#ref-36) allows `map.try_emplace(sv, ...)` and `map[sv]` on a `std::map` with `std::less<>`, so a
`std::string` is built only if the key is not there yet, and P2495 [[37]](#ref-37) allows
`std::istringstream` from a `string_view`. libstdc++ from GCC 15.2 has neither (checked with
`-std=c++26`). This matters for the conclusion: the fewer reasons there are to hold on to
`const std::string&`, the better standard types solve the problem, and the fewer arguments remain for a
custom one.

## 3. The hypothesis and what was built

The hypothesis was phrased as a proposal for a large codebase: **replace the type of every string
parameter with the new one, and no call gets slower, while some get faster.** Requirements follow
from it. The type must be one, non-template type, or it is not a drop-in replacement. It must
win against, or at least not lose to, the signature it replaces. And the replacement must not break
code: the function body compiles unchanged. The main alternative is not `std::string` by value but a
template with a forwarding reference: it already solves the problem without a library. Hence the goal:
**`StringArg` is a forwarding reference for strings, without a template**, an ordinary signature that
can be virtual and live in a `.cpp`.

**`zecap::StringArg`** is a prototype of such a type. It takes 16 bytes, like `string_view`, and is
passed in two registers. Inside are a pointer, a length, and two bits that record what the caller
passed: a literal, a buffer, a `const std::string&` or a temporary `std::string&&`. The function then decides what
it needs:

```cpp
class User {
public:
    // One signature for every caller; it can be virtual and live in a .cpp file.
    void set_name(zecap::StringArg name) { name_.assign(std::move(name)); }
    static bool is_valid(zecap::StringArg text) { return !text.view().empty(); }
private:
    zecap::String name_;
};

user.set_name("guest");             // literal: kept as a pointer, 0 copies
user.set_name(make_name());         // temporary string: moved
user.set_name(name);                // the caller's string: copied once, unavoidably
```

`view()` only reads. `take()` takes the string into a new object: it moves a temporary, keeps a literal
as a pointer, copies the rest. `assign()` writes into an existing field and reuses its buffer. None of
these functions learns at compile time what it will be given: a function in a `.cpp` is compiled once,
and the kind of source can only be known at run time. Two bits are the minimum needed to record it.
Through an intermediate layer, `StringArg` is passed with one `jmp`: a function that only passes the
string on copies nothing and loses no information about the kind.

**`zecap::String`** is what `take()` returns: either a pointer to a literal or an ordinary
`std::string`. This is "model A". A "model B" was also considered: a custom immutable string with
a reference count, as in Qt or hipstr; it is more compact and cheap to copy. But `std::string` has no
`release()` and cannot hand its buffer to another type, so model B cannot take a temporary
`std::string` without a copy. By estimate, it could win only where long strings are often kept for
long: a reference-counted copy is cheaper than a `malloc`. Both models were implemented and measured;
model B lost (section 5).

**Literals without a suffix.** To keep a literal as a pointer, one must be sure it is indeed a literal
with static storage duration. A constructor from `const char (&)[N]` does not do: a local array on
the stack also matches it, and a pointer into a stack frame that no longer exists would then be kept as
a literal. So the constructor from an array is `consteval`: a literal passes, a local array is a compile error. A
`const char*` has to be taken by a template: an ordinary constructor from it would win overload
resolution and grab literals. Tests in `tests/compile_fail` check this.

**The "parameter only" rule.** `StringArg` refers to the caller's objects, so it must not be stored,
like `llvm::Twine`. The type itself enforces the rule: copying is forbidden, and `take()` can only
be called on an rvalue (`take() &&`). `[[clang::lifetimebound]]` on the constructors adds Clang
warnings. It was checked to catch a view or `c_str()` of a temporary string, a `StringArg` in a local
variable made from a temporary string, and returning a `StringArg` that refers to a local buffer. But it
sees only one expression: storing a `StringArg` in a member, returning through a named variable and
capturing in a lambda that runs later all pass without a warning (ASan catches the last as
`stack-use-after-scope`). GCC 15 does not know the attribute. So the attribute is an extra safeguard,
and the rule is enforced by the type itself and by review; a deferred lambda should capture the result
of `take()`, not the `StringArg`. One weakening is deliberate: the type accepts a temporary `std::string`, otherwise
`take()` could not move it. As a parameter this is safe, but a `StringArg` in a local variable made from
a temporary string dangles in GCC without a warning.

**`StringListArg`** (a prototype, [benchmarks/string_list_arg.hpp](benchmarks/string_list_arg.hpp)) is
the same idea for lists: one 16-byte parameter takes a braced list of literals, a `vector<string>`, a
`vector<string_view>`, a moved vector, even a mixed list. A braced list becomes
`std::initializer_list<StringArg>`: what is const is the `StringArg` itself, not the string it refers
to. So a temporary string from such a list can be moved, which `std::initializer_list<std::string>`
cannot do. The list is iterated only through `for_each`, without range-for: an iterator would check the
kind of list on every element, and Clang does not hoist that check out of the loop. There are two ways
to keep it: `take()` returns a `std::vector<zecap::String>` and keeps literals without a copy;
`take_strings()` returns a `std::vector<std::string>` and takes a temporary vector whole. The
measurements gave no universal answer: the choice depends on the type of the callee's field.

## 4. How it was measured, and why this way

The method received a lot of attention, because the first runs led to wrong conclusions.

**The success criterion was set before judging.** In the bad cases, where an ordinary signature makes an
extra copy or `malloc`, `StringArg` must be clearly better. In the good cases, where the ordinary
signature is already optimal, no worse. The comparison is in percent against the ordinary way, not in
nanoseconds. The rule was introduced after a mistake: an early summary called `StringArg` "not slower"
because the difference was "within 1-3 ns". But these operations take 2-10 ns, and those 1-3 ns hid losses of
15-130%.

**The functions under test are in a separate `.cpp` and are built without LTO.** This is a condition of
the measurement, not a verdict on LTO. If the compiler sees the function at the call site, it can inline
it into the benchmark, see a constant and remove the kind check, and the measurement would not show the
call of interest. Real code often calls functions across library boundaries, where LTO does not reach,
and that is the call to measure. What LTO gives where it is possible is described separately below.

**The machine is prepared.** One core is isolated from other programs, the frequency is fixed at
2.0 GHz, turbo is off (`scripts/bench_machine.sh on|off`). GCC 15.2 and Clang 21 with libstdc++,
`-O3 -march=native`, an Intel i9-10885H. Every `malloc` is counted.

**Every benchmark runs in 5 separate processes, and the median is taken**
([benchmarks/run_layouts.py](benchmarks/run_layouts.py)). Repetitions within one process agree to
fractions of a percent, while between processes the time of the same benchmark can differ. There are
two causes. Both were checked separately with [benchmarks/layout_check.py](benchmarks/layout_check.py):
a cell was run in 10-50 processes with a random memory layout (ASLR) and in as many without it.

The first cause is the memory layout. Each process gets its own random placement of stack and heap, and
with some placements the same code runs slower. Without ASLR every process gave the same time. With
ASLR most processes gave that same time, and some were steadily slower: by 7-39% in the cells checked.
The largest effect was with Clang when keeping a long temporary string: 34.5 ns in an ordinary process
and up to 47.9 ns in a slow one. The counters of store-forwarding stalls and branch mispredictions did
not grow in the slow processes, so the exact cause was not established. The effect itself is known: the
dependence of the time on the memory layout is described by Mytkowicz et al. [[38]](#ref-38), and the
Stabilizer tool [[39]](#ref-39) changes the layout while a program runs so that such measurements can
be averaged.

The second cause is one-off outliers. In the full run, in 0.6-1.4% of the cells the worst process was
more than 30% slower than the best, and in some cells 50-166% slower. Such large differences did not
reproduce when checked again: in the same cells the spread between processes was 0-25% with ASLR and
close to zero without it. So, besides the layout effect, the full run had one-off outliers whose source
was not established.

The effect on the results is small. In the full run (1160 cells per compiler) the median spread between
processes is 1%, and 6% of the cells spread by more than 10%. The median over five processes almost
always removes both slow layouts and one-off outliers, so every number in this README is a median.
Turning ASLR off also gives stable numbers, but fixes one layout: in the cells checked it was the fast
one, but for another build that is not guaranteed.

**Anomalous results were investigated, not discarded.** When a result looked suspicious, the cause
was found with CPU counters (`perf stat`) and the assembly. That is how almost all fixes in the library were found, and
the reason `any_view` is slow (section 6).

## 5. A single string: what the measurements showed

**Bad cases: clearly better, as expected.** Keeping a literal with `StringArg` is 53-82% faster than any
ordinary way, without `malloc`: the literal is kept as a pointer. Passing through three layers adds
almost nothing: for `StringArg` two extra layers add 0.1-1.5 ns by the median, about as much as for
`string_view` with a copy at the end (0.7-1.0 ns). For `std::string` by value they add 10-14 ns. For a
reference-counted string they add 2-12 ns, and when every layer copies it, 55-91 ns for a long string:
each copy is an atomic change of the counter, although no `malloc` is added. Reading a literal or a buffer instead of `const std::string&` is 33-86% faster,
because no temporary string is built.

**Good cases: "no worse" is not met.** Against the signature `StringArg` would replace:

- reading, against `string_view`, it loses up to 38% with GCC (a buffer and a long literal), and with
  Clang it wins up to 20% on a literal and a buffer;
- reading a `std::string`, it is slower than both `const std::string&` and `string_view`: by up to 21%
  with GCC, by 33-75% with Clang;
- keeping a non-literal, it is up to 39% slower than the best ordinary way, and in half the cases more
  than 12% slower.

The causes. An ordinary signature knows the kind of string at compile time; `StringArg` learns it at run time,
so every operation starts with a check. The check itself costs a fraction of a nanosecond. What follows
it costs more. The compiler lays the kinds out on different code paths, and one of the paths always sits
behind a taken jump: on a 5-cycle operation, 2 extra cycles are +40%. Keeping a non-literal goes through
an out-of-line function that needs its own registers. Some causes were found and fixed: a string in a
new object was built through a temporary, the kind was checked twice in a row, a literal was copied into
the field through the stack with a store-forwarding stall (2.5-3.3 times more than needed), and in Clang the
length computation created a false dependency between calls. After the fixes, some reading cases caught
up with the ordinary signatures (a literal with both compilers, a buffer with Clang), but not all. What
remains is the price of the approach, not a bug: a type that learns the kind at run time cannot avoid
overhead where an ordinary signature knows it in advance.

**Short strings have almost no bad cases.** libstdc++'s `std::string` keeps a string of up to 15
characters (libc++: up to 22) inside itself, without `malloc`, so copying it costs a few nanoseconds. `StringArg` has
almost no opportunity to win here, but it can lose. This matters, because real programs probably have
many short strings: identifiers, codes, keys, field names.

**LTO and PGO do not solve it.** With LTO, GCC makes, for some of the calls, a separate copy of
the function for each kind of argument and removes the check in it. This helps, but not fully: losses against `string_view` drop to 32 instead of 47 of 260
comparisons. Clang does not do this, and LTO gives it nothing. PGO hurts both: the function is called
with every kind, there is no frequent kind, and optimizing for "the frequent" path slows the others. This measurement was made on an earlier
version of the library and was not repeated after the latest fixes.

**In cold code the loss is larger.** All the measurements above are hot: the function is called millions
of times in a row, its code and data are in the cache, the branch predictor is trained. A rarely called
function in a large program has none of that. The cold mode of the benchmarks (`ZECAP_BENCH_COLD=l1` or
`l2`) runs unrelated code and data before every call. In `l1` mode about 50 KB of code and 64 KB of data
evict L1 and the branch tables; in `l2` mode about 400 KB of code and 1 MB of data evict L2 as well.
The conclusion does not change, it gets stronger. On `l2` a literal is kept 38-96% faster than through
`string_view`, while keeping a `std::string` is up to 82% slower with GCC and up to 46% with Clang. By the
median, against the best ordinary way, `StringArg` is 9-70% slower when reading and 14-35% slower when
keeping. The cold measurement is noisy: the median spread between processes is 3-8% on `l2` and about 9%
on `l1`, so only large shifts are reliable. An earlier measurement gave the same picture.

**Model B lost.** The reference-counted string was never noticeably faster than the other ways on one
thread. Even where it was expected to win (a 200-byte string kept in 4 more places), the atomic
increments and decrements cost more than 4 `malloc`s with copies in model A: 86 ns against 77-79 ns. Its only measured advantage is size, 16 bytes against 40.

**Reading a kept field costs more too.** The measurements above are about getting a string into a field.
But `zecap::String` checks its kind on every `view()`, and the object is 40 bytes instead of 32
(benchmark `field/`). A getter in a `.cpp` file that reads the pointer and the size takes 2.0 ns on a
`std::string` field; on a `zecap::String` holding a literal 2.3 ns with GCC and 2.8 ns with Clang,
holding an owned string 3.7 ns with GCC and 4.0 ns with Clang. That is up to +100%, or up to 2 ns on
every read. A loop over 1024 fields with short strings is 50-85% slower with `zecap::String`: 1.6 us
against 0.9-1.0 us. With long strings there is almost no difference: the time goes into reading the
strings themselves from separate blocks of memory. The worst case is GCC with fields that mix literals
and owned strings at random: the branch on the kind is not predicted, and the loop takes 5.5 us, 3-6
times as much. Clang does without the branch here (1.6-1.8 us). So the field type has its own price,
paid on every read, not once on the write. But that is the price against libstdc++, where
`std::string` always holds a ready pointer to its text. In libc++ `std::string` itself checks
whether the string is short or long, and there the getter costs the same with both types (2.5 ns),
and the loop over fields is even faster with `zecap::String`: 1.1-2.5 us against 2.8-3.2 us.

**Where `StringArg` is useful.** In the "reads always, keeps sometimes" case (a cache, an
"if changed" setter) the worst case of `StringArg` is milder than that of any ordinary signature:
+33...+52% against the best of them. `const std::string&` and `std::string` by value have worst cases of
+224...+538%, because they build a string on every call even when they only read. `string_view` has a
worst case of +41...+102% (more in section 7). But `StringArg` is rarely the best.

The result for a single string: the advantage of `StringArg` is not speed but one signature that does
not have to change when the function starts keeping the string. The condition "the replacement makes
no call slower" is not met.

## 6. A list of strings: where the problem is significant

**Against ordinary signatures.** Here the results differ. In the bad cases `StringListArg`
is 53-92% faster and saves 1 to 17 `malloc`s per call: 8 literals that `const std::vector<std::string>&`
reads in 63-243 ns, the prototype reads in 16.5-19.6 ns. In the good cases, on 128 elements the prototype
is no slower than the best ordinary way in 4 of 12 cases on each compiler. In the others it loses 0-4%,
except two keep cases: +10% with GCC and +11% with Clang. On 8 elements the gap is larger: the cost of the call itself shows
(3.0-5.8 ns against 1.1-3.8 for a template), and braced literals read 50-65% slower than through a
template, because each element checks its own kind. So for lists the gap with ordinary signatures is
several-fold, and a single parameter type is needed more here than for one string.

**Against type erasure.** One non-template signature for any list can also be obtained without a
custom type, through type erasure. There are two existing ways: a callback, like OpenTelemetry's
`KeyValueIterable` [[29]](#ref-29) (one virtual call per list, which calls the function's code for each element), and
`std::ranges::any_view` from P3411 [[30]](#ref-30) (each iterator step is an indirect call). The question is how much
more this costs. For `any_view`, the Beman reference implementation [[32]](#ref-32), version 1.1.0, was measured with
`std::string_view` elements, so that the parameter accepts both `vector<string>` and `vector<string_view>`.

How to read the table below. The time a function takes to read a list of N strings has two parts:

- **the cost per call**, paid once however many strings there are: passing the parameter, entering the
  function, setting up the loop;
- **the cost per element**, paid for every string: moving to the next one and reading it.

To separate the two, each way was measured with 8 and with 128 strings. For example, with GCC a template
reads 8 strings in 16 ns and 128 in 200 ns. The extra 120 strings cost 184 ns, that is ~1.5 ns per
element. Of the 16 ns for 8 strings, the eight elements take 12 ns, which leaves ~4 ns for the call
itself.

The costs for reading short strings, in ns. Where a range is given, it covers the two kinds of list a
caller has: `vector<std::string>` and `vector<std::string_view>`.

| way | per element, GCC | per element, Clang | per call, GCC | per call, Clang |
|---|---|---|---|---|
| template `R&&` | 1.5 | 1.4 | 1.4-3.8 | 1.1-1.3 |
| `StringListArg` | 1.5 | 1.1 | 3.0-5.8 | 5.0-5.5 |
| callback | 3.1 | 2.7-3.1 | 6.8-7.8 | 4.8-6.2 |
| `any_view<std::string_view>`, Beman 1.1.0 | 15.6 | 12.5-14.7 | 2.1-2.7 | 7.3-8.4 |
| `any_view` with reference elements (control) | 3.6 | 4.2 | 14.3 | 12.2 |

For long lists the cost per element decides; for short ones both matter. For example, with GCC a list
of 8 strings in a `vector<std::string_view>` takes 16 ns to read through a template, 18 through
`StringListArg`, 32 through a callback and 127 through `any_view`: its call is cheap, but each element
costs 10 times as much.

Per element, `StringListArg` costs as much as a template: it looks at the kind of list once per call,
and the loop then runs in the function itself. The callback is twice as expensive: an indirect call per
element. And `any_view<std::string_view>` is 9-11 times as expensive as a template. Against `any_view`
the prototype lost none of 56 comparisons (reading and keeping, both compilers), against the callback
two, both by 6%: keeping 8 literals with Clang. When keeping, type erasure has
one more limitation inherent in its design: it cannot take a temporary vector and copies it, with twice the
`malloc`s and 2-4 times the time.

**But the cost of `any_view` is mostly the cost of the implementation.** The control, `any_view` with
reference elements, is 3-4 times faster, although it executes only 1.4 times fewer instructions per
element: 23 against 31-33. So what is expensive is not
type erasure as such, but how the implementation returns an element by value: it assembles a
`std::optional<std::string_view>` in memory with narrow stores and immediately reads it back with wider
loads, and the CPU cannot forward data from such stores to such loads, so it waits for them to reach the
cache. The `ld_blocks.store_forward` counter shows two such stalls per element for `any_view` by value
and none for the control, with both compilers. Nothing in the P3411
interface requires this. A fix inside the iterator, checked locally, removes the stalls: about 4 ns per
element instead of 12.5-16. So about 80% of the gap to a template came from the implementation, and the
cost of type erasure itself is about 2.5 ns per element. The P3411 authors measure `any_view` as a
function parameter against `const std::vector<std::string>&` themselves (section 7.13.4 of the paper
[[30]](#ref-30)): 4-7 times slower per element in their setup.

The result of the comparison. A custom type (`StringListArg`) is faster than `any_view`, both today
and after the implementation fix. But after the fix the difference is about 2.5 ns per
element, and `any_view` brings what a custom type does not have and will not have: a place in the
standard.

## 7. Recommendations: which parameter type to use when

This is the practical result of the measurements, for ordinary code, with no additional library.

**The fastest is a template**, `template <class S> void f(S&& s)`: it is optimal for every caller,
whether the function reads the string or keeps it. If the function is defined in a header anyway, it
is the best option. But it does not always fit: a virtual function, a function behind a `.cpp` or library boundary,
a function where compile time and code size matter, none of these can be a template. And a template does
not accept a braced list `{"a", "b"}`: the type is not deduced. For all those cases:

**The function only reads the string: `std::string_view`.** Literals, buffers and message slices are passed
without a copy, and reading from a `std::string` costs as much as through `const std::string&` (in the
measurement the difference is within 0.6 ns either way). This shows why `const std::string&` is a poor default. It is
not slower when the caller already has a `std::string`. But when a literal or a `string_view` is passed,
a temporary string is built on every call, with a `malloc` if it is long. On such calls `string_view` was 17-90% faster
than `const std::string&` in the measurement. A string
reference can be 0.5-3 ns faster than `string_view` when the caller already has a
`std::string`, and it is necessary in only one case, described below.

**The function keeps the string in a new object: `std::string` by value and `std::move` into the
field.** A temporary is moved, a literal or a view is copied once, and that copy is needed anyway. One
signature for every caller. For long strings it is at most 11% slower than the best way. For short
strings with GCC it is 50-91% slower than `string_view` copied into the field: a short string is cheap
to copy, while creating the temporary parameter and moving it cost more. If the function keeps mostly
short strings and callers rarely pass temporaries, `string_view` with a copy is faster here.

**The function overwrites the same field again and again: `std::string_view` and `field_.assign(sv)`.**
Here by value loses: a long string is built anew on every call, with its own `malloc`, and the field's
old buffer is thrown away (in the measurement 21-25 ns with a `malloc` against 9.5-12.5 ns for
`string_view` copied into the existing buffer). If callers mostly pass temporaries, by value wins again:
they are moved.

**The function reads always and keeps sometimes: `std::string_view`.** For example, a cache that keeps
the string only on a miss, or a setter that writes the value only if it changed. The rules above do not
fit here: the function both reads and keeps, but which one a given call does is not known in advance.
`const std::string&` and by value build a `std::string` from a literal or a view on every call,
including the calls that only read. If the function never keeps, a long literal costs them 16-29 ns and
one `malloc`, and `string_view` 4-9 ns without `malloc`. `string_view` builds nothing to read and copies
the string only when it is actually kept. So of the three ordinary signatures it is the safest: by the
median it is the best (0% against the best of the three with both compilers), and in the worst case it
loses 41-102% to it. `const std::string&` has a worst case of 233-500%, by value 224-538%.

`string_view` loses in two situations. The first: the caller already has a `std::string`, and the
function rarely keeps. Then `const std::string&` is 2-3 ns faster (up to 50%). The second: the function
keeps often, in half the calls or more, especially into a new object. Then by value is better, most of
all with Clang and when callers pass temporaries that can be moved: in the worst case `string_view` is
twice as slow (57 ns and 2 `malloc`s against 28 ns and one). If it is known in advance that the function
keeps the string almost always, by value is better.

**The string must be passed on to an API that needs `std::string` or `c_str()`:** `const std::string&`,
but only at that boundary. When `std::cstring_view` (P3655 [[33]](#ref-33)) arrives, the `c_str()` case goes away; where an API needs an actual `std::string`, the reference stays.

**Four overloads** are optimal, but rarely worth four functions per parameter. When keeping into a new
object, the by-value rule trails them by 0-11% for long strings and by more for short ones (see above),
and for an overwritten field `string_view` with `assign()` replaces them.

**Don't keep a `string_view` past the call**, and don't capture it in a lambda that runs later: keep
`std::string(sv)`.

**Lists of strings.** To read: `std::span<const std::string_view>` if callers have views, or a template.
To keep: `std::vector<std::string>` by value and `std::move`. `const std::vector<std::string>&` for a
read-only parameter is the worst choice if callers pass literals or views: a vector is built on every
call, up to 17 `malloc`s. If one non-template signature for any range is needed, that is
`std::ranges::any_view` from C++29; while its implementations charge a lot per element by value, measure
it for hot code. In C++23 `std::generator<std::string_view>` gives such a signature, but the caller has to
write a coroutine rather than pass a container, so it fits only if the list is built on the fly anyway.

Summary:

| the function... | take |
|---|---|
| can be a template | `template <class S> f(S&&)` |
| only reads | `std::string_view` |
| keeps into a new object | `std::string` by value + `std::move` |
| overwrites the same field | `std::string_view` + `assign()` |
| reads always, keeps sometimes | `std::string_view`; if it keeps almost always, `std::string` by value |
| passes on to an API that needs `c_str()` | `const std::string&`, only at that boundary |
| reads a list | `std::span<const std::string_view>` or a template |
| keeps a list | `std::vector<std::string>` by value + `std::move` |
| takes any list through one signature | `std::ranges::any_view` (C++29); if the list is built on the fly, `std::generator` (C++23) |

**Moving existing code to `string_view`: bottom up.** The rules above say what a parameter should be.
In existing code, where every parameter is `const std::string&`, there is also the question of order:
if signatures are changed in an arbitrary order, an intermediate state can be worse than the original.

The reason is that the conversions between the two types are not symmetric. A `std::string` turns into
a `string_view` implicitly and for free. The other way is explicit: the `std::string` constructor from
`string_view` is declared `explicit`, so that a copy with a `malloc` is visible in the code. So where a
view reaches a place that expects a `std::string`, the code does not compile until the copy is written
out. The places below were checked with GCC 15.2 and Clang 21.1.8 with libstdc++ (the last two rows only with GCC 15.2); `sv` is a parameter
of type `std::string_view`:

| code | C++20 | C++26 |
|---|---|---|
| `old_api(sv)`, where `void old_api(const std::string&)` | does not compile | does not compile |
| `return sv;` from a function that returns `std::string` | does not compile | does not compile |
| `names.push_back(sv)`, where `names` is a `std::vector<std::string>` | does not compile | does not compile |
| `names.emplace_back(sv)` | compiles | compiles |
| `User{.name = sv}`, where the field `name` is a `std::string` | does not compile | does not compile |
| `std::stoi(sv)` | does not compile | does not compile |
| `str + sv` | does not compile | compiles (P2591 [[34]](#ref-34)) |
| `std::istringstream s(sv)` | does not compile | compiles per the standard (P2495 [[37]](#ref-37)), not yet in libstdc++ 15 |
| `m.try_emplace(sv, v)`, where `m` is a `std::map<std::string, V, std::less<>>` | does not compile | compiles per the standard (P2363 [[36]](#ref-36)), not yet in libstdc++ 15 |

One more junction is the terminating null. C functions (`fopen`, `getenv`, `strtol`, `printf("%s")`)
need a copy, `std::string(sv).c_str()`, until `std::cstring_view` arrives (P3655 [[33]](#ref-33)). There
is also a danger in the other direction: `std::string_view v = make_name();` compiles, and `v` points to
a temporary string that is already destroyed. Clang warns about it (`-Wdangling-gsl`), GCC does not.

This asymmetry is why moving top down does harm. Say a string passes through three functions, and all
three take `const std::string&`. The caller has a `std::string`, it goes down by reference and is never
copied. If the middle function is moved to `string_view` while the bottom one stays on
`const std::string&`, the middle one has to build `std::string(sv)` to call the bottom one. A copy
appears, and for a long string a `malloc`, which were not there before. If the bottom function is moved
first, the middle one passes it its `std::string` as a view, for free, and nothing gets worse.

Hence the order:

1. First come the functions that only read the parameter: compare it, search in it, parse it, print it,
   pass it to functions that already take `string_view`. Their parameter becomes `std::string_view`, and
   no new copy appears anywhere.
2. After that, passing the string to them is reading as well, and their callers become functions of the
   same kind. They are moved next, and so on, layer by layer, upwards.
3. The move stops at functions that keep the string: the rules for keeping above apply to them. It also
   stops at boundaries that need a `std::string` or `c_str()`, that is, C APIs and third-party libraries
   with `const std::string&`. There `const std::string&` stays.
4. Virtual functions and functions whose address is taken change only together with all their overrides
   and all the places that hold their address. They are easier to move last.

In the body of a moved function a view does not behave like a string, and this needs checking:
`substr()` returns a `string_view`, not a new string, so a result that is kept has to be copied; there is
no `c_str()`; a terminating null is not guaranteed.

The first step lends itself to automation, because "only reads" is a property of the function body that
a syntax tree analyzer can see. This is how the `stringviewparam` Clang plugin in LibreOffice works
[[40]](#ref-40). It looks for parameters of LibreOffice string types (`OUString`, `OString`), by value or
by const reference, that the body only reads, and suggests replacing them with `std::u16string_view` or
`std::string_view`. "Only reads" is defined by a list of allowed uses: conversion to a view, comparison,
`+`, `[]`, the right-hand side of `+=`, calls of methods that have a view counterpart. Any other use, such
as passing it on as a string, removes the parameter from the candidates. So the plugin itself leads the
move bottom up: once a lower function takes a view, passing to it becomes an allowed use, and the plugin
suggests the next layer. It skips virtual functions, functions whose address is taken, and exported
functions: there the decision cannot be made from one body.

Code with `const std::string&` everywhere is usually not like that by mistake: one type removes the
junctions in the table above. The copies do not disappear, though: they move to the callers that pass
literals and views, and they are not visible in the code. Moving bottom up removes those copies and
creates no new ones at the junctions.

## 8. Directions dropped, and why

The directions below were considered and rejected, each with its reason.

**A reference-counted string (model B).** Measurement showed no win in any single-thread case, and a
copy costs an atomic operation and keeps the whole buffer alive even when a 4-byte slice is needed.

**Zero-copy as the library's core.** Arenas and shared buffers are already implemented, maturely and
widely. Another implementation would add nothing new.

**A compile-time design.** `StringArg` loses because the kind of source (a literal, a buffer, a
`const std::string&` or a temporary `std::string&&`) is known only at run time. The idea considered was
to move that knowledge to compile time. The parameter type carries the kind as a template parameter, for
example `Source<K>`, where `K` is one of the four kinds. The function body is written once as a template
over `K` and explicitly instantiated in the `.cpp` for all four kinds. The body stays in the `.cpp`, each
caller goes straight to the version for its kind, and no kind check is needed. The same idea can be
written in other ways (CRTP, a set of functors), but the substance is the same: the function body exists
in a separate version for each kind.

The kind check would go away, but so would the main requirement, one non-template signature:

- The function is no longer one function. A template cannot be virtual, and four explicit versions are
  four virtual functions in the interface instead of one. A pointer can be taken only to one of the
  versions.
- Every intermediate layer that passes the string on must also become a template over the kind.
  `StringArg` goes through such a layer with a single `jmp`.
- There are four versions for each string parameter: 16 for a function with two such parameters, 64
  with three.
- The replacement is no longer mechanical: both the declaration and the body have to be rewritten.

In substance these are the same four overloads or the `S&&` template, only with an explicit list of
kinds. They are available without a library, and a new type would add nothing to them.

Behind this is a general limit. The kind of source is known at the call site, but it is needed in the
function body. If the body is compiled separately and does not see the call, the kind can cross the
boundary only as data, and the body has to look at it. So of three properties, only two can hold at
once:

1. one signature for every caller;
2. the function treats each kind of source in the best way: builds nothing in order to read, and moves
   a temporary string instead of copying it;
3. no kind check at run time.

`string_view`, `const std::string&` and `std::string` by value give the first and the third; overloads and
the template give the second and the third; `StringArg` gives the first and the second. Where the compiler
sees both sides (when inlining, and in GCC also with LTO), it does by itself what a compile-time design
would do, and the check disappears without a change of signature. The compile-time design itself was not
implemented or measured: it was rejected at the level of requirements, before any measurement.

**Keeping literals without a copy, alone.** A real win, but narrow: literals and non-literals rarely end
up in the same field (error messages, perhaps).

**A migration tool.** `StringArg` could hand the original `std::string` to an old `const std::string&`
API where an intermediate `string_view` layer has to copy. But on reads `string_view` is faster than
`StringArg`, and a move to `string_view` can be finished bottom-up. An advantage that lasts only during a
migration does not justify adopting a library.

**A custom list type** (`StringListArg`). Its measurements are good, but it is a specialized type, and
introducing it into interfaces makes little sense when the standard is getting an equivalent. More in
the conclusion.

## 9. Conclusion

**A single string: further development is not justified.** `StringArg` wins where ordinary
signatures copy, but loses in the common good cases: up to 39% when keeping, up to 75% when reading, and that is a consequence of the approach
itself, not of an unfinished implementation. And on short strings, which real code probably has many of, it has
almost nothing to win. The condition "the replacement makes no call slower" is not met. And the standard itself is
removing both reasons why code today writes `const std::string&` instead of `string_view`: concatenation
with a view already in C++26, `c_str()` once `std::cstring_view`, aimed at C++29, is accepted (section 2). Most of the benefit comes from the rules in section 7, and they
need no library.

**A list of strings: the problem is real, but it should be solved within `any_view`.** Here ordinary
signatures are several times slower, and a single parameter type is needed. But a custom type has
no path to adoption: the interfaces of a large codebase are unlikely to be moved to a type from a
small third-party library. `std::ranges::any_view` has that path: on 18 November 2026 LWG voted
10-0-0 to put P3411R7 into C++29, and the paper was approved in plenary [[31]](#ref-31). Its interface
is fixed, while the iterator internals are left to implementations, and the comparison in section 6 showed that this is where most of its
cost lies. The difference between a custom type and `any_view` with a fixed implementation is about
2.5 ns per element, which does not justify a separate type.

So further work should be done not on `StringListArg` but on `any_view`: making a list of strings
passed through it cost almost as much as through a template. This project's benchmarks are a basis for
that work: they show
where and why `any_view` is expensive, and they set the reference (`StringListArg` and the template) to
compare it against.

Limits of these conclusions: everything was measured on one CPU (Intel Comet Lake), with GCC 15 and
Clang 21, mostly with libstdc++; with libc++ the single-string and list benchmarks were repeated, see below. MSVC, AppleClang and other CPUs were not checked.

With libc++ (Clang 21, build variant `clang-libcxx`) every single-string and list benchmark was
repeated, in one session with Clang and libstdc++. The conclusions are the same. A literal is kept
44-79% faster than with the best ordinary signature (50-75% with libstdc++ in the same session). Keeping anything but a
literal is up to 39% slower (up to 21% with libstdc++ in the same session). Reading a `std::string` is up to 116% slower
(up to 72% with libstdc++ in the same session). That libc++ keeps up to 22 characters inside the object, not 15, did not
affect the conclusions: in the benchmarks a short string is 4 characters, a long one 66.

The measurements are single-threaded, on glibc's standard `malloc`, with an almost empty heap. In a
multithreaded program with a fragmented heap `malloc` usually costs more. That would make saving a
`malloc` on literals worth more, but would not remove the losses on reading: there no signature calls
`malloc`. Nothing was measured under allocator pressure (several threads, jemalloc, tcmalloc).

## 10. Repository, build, benchmarks

```
include/zecap/     StringArg, String, StringLiteral, config (header-only, C++20)
tests/             GoogleTest tests, allocation tests, compile-fail tests
benchmarks/        the benchmarks named in this README, report tools
scripts/           Docker build, dev container, benchmark machine setup
Dockerfile, conan/, conanfile.txt, CMakeLists.txt, CMakePresets.json, .github/workflows/
```

The library has no dependencies. GoogleTest, Google Benchmark and RapidJSON are used only by tests and
benchmarks (`-DZECAP_BUILD_TESTS=OFF` turns them off); conan installs them. Beman any_view 1.1.0 is used
only by the benchmarks; when it configures the build, CMake downloads the archive of its commit `beed5a3`
and checks the archive's SHA256. The public headers need only C++20.

Everything builds inside the Docker image CI uses (Ubuntu 26.04, GCC 15, Clang 21); the script also runs
the tests:

```bash
./scripts/build.sh                      # gcc, release
./scripts/build.sh -c clang -t asan     # compiler: gcc | clang | clang-libcxx; type: release | debug | asan | tsan
```

Each combination is built in `build/<compiler>-<type>`.

The scripts in `scripts/` can be run from any folder:

| script | what it does | when to run it |
|---|---|---|
| `build.sh` | builds the Docker image, then, in a one-off container, installs the dependencies with conan, builds and runs the tests; `-c`: gcc, clang or clang-libcxx, `-t`: release, debug, asan or tsan, `--no-tests`: no tests | for any build and check |
| `dev.sh` | builds an image with gdb, valgrind and git, starts the container `zecap-dev-container` and opens a shell in it; VS Code can attach to that container | to work on the code inside the container |
| `inspect_build.sh` | opens a shell in the same image that `build.sh` and CI build in | to find out why a build fails |
| `prepare.sh` | the common part of the three scripts above: the image, the conan cache, mounting the project folder | not run by itself |
| `build/run_conan.sh`, `build/run_cmake.sh`, `build/run_tests.sh` | build steps inside the container | not run by hand: `build.sh` and CI call them |
| `build/run_benchmarks.sh` | runs the benchmarks in one process, without isolation; arguments after the compiler go to the benchmarks, for example `--benchmark_filter=keep/` | for a quick look; the figures in this README come from `run_layouts.py` |
| `bench_machine.sh` | `on` prepares the machine for a measurement (performance profile, no turbo, pinned frequency, interrupts moved off the benchmark core, access to `perf`), `off` restores the previous state, `status` checks | `on` after every reboot before measuring, `off` after measuring |

The benchmark core itself is isolated by Linux kernel boot parameters (`isolcpus=2,10 nohz_full=2,10
rcu_nocbs=2,10`); `bench_machine.sh` only checks them. CI (`.github/workflows/ci.yml`) builds and tests
release, asan and tsan with both compilers on every push and pull request.

**Running the benchmarks.** The benchmarks are built along with the tests; all of them are in one
binary, `build/<compiler>-release/bin/zecap_benchmarks`. The figures in this README were obtained like this:

```bash
./scripts/build.sh && ./scripts/build.sh -c clang   # build and test in the container
sudo scripts/bench_machine.sh on                    # isolated CPU, 2.0 GHz, no turbo; "status" checks
for c in gcc clang; do
    python3 benchmarks/run_layouts.py build/$c-release/bin/zecap_benchmarks \
        '^(keep|read|layers|long|multi|maybe|maybe_fresh|list_read|list_keep|list_any|field)/' \
        build/bench_results/$c.json --processes 5
done
sudo scripts/bench_machine.sh off                   # restore the machine
```

The cold-mode figures come from the same loop with the environment variable `ZECAP_BENCH_COLD=l1` or `l2`,
the libc++ figures with the compiler `clang-libcxx` (`./scripts/build.sh -c clang-libcxx`, then `c` = `clang-libcxx`).

`run_layouts.py` runs every benchmark in 5 separate processes on the isolated CPU, in 5 rounds in
shuffled order, and writes the median over the processes with the minimum and the maximum. A full run
takes about 20 minutes per compiler. The tables and summaries are built from the JSON like this:

```bash
python3 benchmarks/summary.py            build/bench_results/gcc.json build/bench_results/clang.json
python3 benchmarks/report.py             build/bench_results/gcc.json build/bench_results/clang.json
python3 benchmarks/report.py --criterion build/bench_results/gcc.json build/bench_results/clang.json
python3 benchmarks/report.py --replace   build/bench_results/gcc.json build/bench_results/clang.json
```

- `summary.py`: the summary figures: dependence on the memory layout, the cost of extra layers, long
  strings, "reads always, keeps sometimes", lists through type erasure per element and per call;
- `report.py`: a table per group: a row per case, a column per style, the time in ns and the `malloc`
  count per call;
- `report.py --criterion`: `StringArg` against the best and the worst ordinary style in each case;
- `report.py --replace`: `StringArg` against the signature it would replace, marked `better`, `ok` or
  `WORSE` in each case, with a total table.

To check how much single benchmarks depend on the memory layout: N processes with ASLR and N without,
each with its time, store-forwarding blocks and branch mispredictions (needs `perf`):

```bash
python3 benchmarks/layout_check.py build/clang-release/bin/zecap_benchmarks \
    'keep/fresh/long/rvalue/arg_take' --processes 10
```

```cmake
find_package(zecap REQUIRED)
target_link_libraries(your_target PRIVATE zecap::zecap)
```

## 11. Sources

Numbers in the text link here.

Parameter passing:

1. <a id="ref-1"></a>[Abseil Tip #1: string_view](https://abseil.io/tips/1)
2. <a id="ref-2"></a>[Abseil Tip #117: Copy Elision and Pass-by-value](https://abseil.io/tips/117)
3. <a id="ref-3"></a>[Abseil Tip #234: Pass by Value, by Pointer, or by Reference?](https://abseil.io/tips/234)
4. <a id="ref-4"></a>[Raymond Chen: if you are going to keep the parameter anyway, you don't need separate `T const&` and `T&&`](https://devblogs.microsoft.com/oldnewthing/20200219-00/?p=103452)
5. <a id="ref-5"></a>[Nicolai Josuttis, CppCon 2017: The Nightmare of Move Semantics for Trivial Classes](https://isocpp.org/blog/2018/06/cppcon-2017-the-nightmare-of-move-semantics-for-trivial-classes-nicolai-jos)
6. <a id="ref-6"></a>[Herb Sutter, CppCon 2020: parameter passing, P0708 and cpp2](https://herbsutter.com/2020/10/26/my-cppcon-2020-talk-video-is-online/)
7. <a id="ref-7"></a>[P2668R0 (discusses P0708)](https://www.open-std.org/Jtc1/sc22/wg21/docs/papers/2022/p2668r0.pdf)

Similar types:

8. <a id="ref-8"></a>[llvm::Twine](https://llvm.org/docs/doxygen/Twine_8h_source.html)
9. <a id="ref-9"></a>[Qt QAnyStringView](https://doc.qt.io/qt-6/qanystringview.html)
10. <a id="ref-10"></a>[KDAB: QStringLiteral without allocation](https://www.kdab.com/qstringview-diaries-advances-qstringliteral/)
11. <a id="ref-11"></a>[Rust Cow](https://doc.rust-lang.org/alloc/borrow/enum.Cow.html)
12. <a id="ref-12"></a>[hipstr](https://www.github.com/polazarus/hipstr)
13. <a id="ref-13"></a>[const_string](https://github.com/max0x7ba/const_string)
14. <a id="ref-14"></a>[lite_str](https://github.com/miki151/lite_str)
15. <a id="ref-15"></a>[Str, Omar Cornut](https://github.com/ocornut/str)

Zero-copy:

16. <a id="ref-16"></a>[std::pmr::monotonic_buffer_resource](https://en.cppreference.com/w/cpp/memory/monotonic_buffer_resource)
17. <a id="ref-17"></a>[protobuf: arenas](https://protobuf.dev/reference/cpp/arenas)
18. <a id="ref-18"></a>[simdjson](https://simdjson.github.io/simdjson/md_doc_2basics.html)
19. <a id="ref-19"></a>[ClickHouse Arena (copy in Apache Doris)](https://apache.googlesource.com/doris/+/HEAD/be/src/core/arena.h)
20. <a id="ref-20"></a>[Cap'n Proto](https://capnproto.org/cxx.html)
21. <a id="ref-21"></a>[folly::IOBuf](https://mrdocs.com/demos/develop/folly/html/folly/IOBuf.html)
22. <a id="ref-22"></a>[bRPC IOBuf](https://brpc.apache.org/docs/c++-base/iobuf)
23. <a id="ref-23"></a>[Seastar temporary_buffer and DPDK](https://groups.google.com/g/seastar-dev/c/dXhG4S7akMg)
24. <a id="ref-24"></a>[Rust bytes::Bytes](https://docs.rs/bytes/1.11.1/src/bytes/bytes.rs.html)
25. <a id="ref-25"></a>[Quill, an asynchronous logger](https://github.com/odygrd/quill)

Lists of strings:

26. <a id="ref-26"></a>[llvm::ArrayRef](https://llvm.org/doxygen/classllvm_1_1ArrayRef.html)
27. <a id="ref-27"></a>[P2447R6: span over an initializer list](https://open-std.org/JTC1/SC22/WG21/docs/papers/2023/p2447r6.html)
28. <a id="ref-28"></a>[P4144R1: remove it from C++26](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4144r1)
29. <a id="ref-29"></a>[OpenTelemetry C++: KeyValueIterable](https://github.com/open-telemetry/opentelemetry-cpp/blob/main/api/include/opentelemetry/common/key_value_iterable.h)
30. <a id="ref-30"></a>[P3411: any_view](https://wg21.link/p3411)
31. <a id="ref-31"></a>[P3411 tracker: cplusplus/papers#2082](https://github.com/cplusplus/papers/issues/2082)
32. <a id="ref-32"></a>[Beman any_view](https://github.com/bemanproject/any_view)

The standard:

33. <a id="ref-33"></a>[P3655: std::cstring_view](https://wg21.link/p3655)
34. <a id="ref-34"></a>[P2591: string and string_view in operator+](https://wg21.link/p2591)
35. <a id="ref-35"></a>[P2502: std::generator](https://wg21.link/p2502)
36. <a id="ref-36"></a>[P2363: heterogeneous lookup in try_emplace and operator[]](https://wg21.link/p2363)
37. <a id="ref-37"></a>[P2495: stringstream and string_view](https://wg21.link/p2495)

Measurement method:

38. <a id="ref-38"></a>[Mytkowicz, Diwan, Hauswirth, Sweeney, ASPLOS 2009: Producing Wrong Data Without Doing Anything Obviously Wrong!](https://doi.org/10.1145/1508244.1508275)
39. <a id="ref-39"></a>[Stabilizer, Curtsinger and Berger, ASPLOS 2013](https://github.com/ccurtsinger/stabilizer)

Migrating code:

40. <a id="ref-40"></a>[LibreOffice: the stringviewparam Clang plugin](https://github.com/LibreOffice/core/blob/master/compilerplugins/clang/stringviewparam.cxx)

## 12. Authorship

The research was done in Claude Code with Anthropic's Claude models. The prototype code, the tests, the
benchmarks and the scripts, running and analyzing the measurements, finding and studying most of the
sources, and this text itself are the work of Claude. The repository owner contributed the original
idea, the questions, the choice of directions, the decisions on what to develop and what to drop, and
the review of the conclusions. Some conclusions were measured again and corrected after that review.

The repository owner is not sure of being the author of this research and asks that all credit for the
work go to Claude.

## License

MIT, see [LICENSE](LICENSE). The repository holds no third-party code: the dependencies are downloaded at
build time, each under its own license.
