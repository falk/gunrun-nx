// Read before every C++ file on Android: what the NDK's C++ library (LLVM 17) does not have yet
#pragma once
#if __cplusplus > 202002L
#include <charconv>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <thread>
#include <type_traits>
#include <utility>
#include <atomic>
#include "../../compat/libcxx_clock_cast.h"
#if defined(_LIBCPP_VERSION) && _LIBCPP_VERSION < 200000
namespace std {
// numbers with a point from text (the text need not end with a zero)
template <class T>
  requires is_same_v<T, float> || is_same_v<T, double>
from_chars_result from_chars(const char* first, const char* last, T& value, chars_format = chars_format::general) {
  char text[128];
  const size_t n = size_t(last - first) < sizeof(text) - 1 ? size_t(last - first) : sizeof(text) - 1;
  if (!n || *first == ' ' || *first == '+') return {first, errc::invalid_argument};
  memcpy(text, first, n), text[n] = 0;
  char* end = text;
  const T v = is_same_v<T, float> ? T(strtof(text, &end)) : T(strtod(text, &end));
  if (end == text) return {first, errc::invalid_argument};
  value = v;
  return {first + (end - text), errc()};
}
#if _LIBCPP_VERSION < 180000
class stop_token {
 public:
  stop_token() = default;
  explicit stop_token(shared_ptr<atomic<bool>> s) : state_(std::move(s)) {}
  bool stop_requested() const { return state_ && state_->load(); }
  bool stop_possible() const { return bool(state_); }
 private:
  shared_ptr<atomic<bool>> state_;
};
class jthread {
 public:
  using id = thread::id;
  jthread() = default;
  template <class F>
    requires(!is_same_v<remove_cvref_t<F>, jthread>)
  explicit jthread(F&& f) : state_(make_shared<atomic<bool>>(false)) {
    if constexpr (is_invocable_v<decay_t<F>, stop_token>) thread_ = thread(std::forward<F>(f), stop_token(state_));
    else thread_ = thread(std::forward<F>(f));
  }
  jthread(jthread&&) = default;
  jthread& operator=(jthread&& other) {
    if (this != &other) End(), state_ = std::move(other.state_), thread_ = std::move(other.thread_);
    return *this;
  }
  ~jthread() { End(); }
  bool joinable() const { return thread_.joinable(); }
  void join() { thread_.join(); }
  id get_id() const { return thread_.get_id(); }
  auto native_handle() { return thread_.native_handle(); }
  bool request_stop() { return state_ && !state_->exchange(true); }
 private:
  void End() { if (thread_.joinable()) request_stop(), thread_.join(); }
  shared_ptr<atomic<bool>> state_;
  thread thread_;
};
#endif
}  // namespace std
#endif
#endif
