#pragma once
#include <functional>
#include <utility>

namespace utils {

// A scope guard is a utility for ensuring that a function is called when the scope exits.
// It is particularly useful for resource management, ensuring that cleanup code such as
// disabling Wi-Fi or deinitializing hardware is executed even if an exception is thrown
// or the function returns early.
template <typename F, typename... Args>
class ScopedGuard {
public:
  ScopedGuard(F&& f, Args&&... args)
      : func_(std::bind(std::forward<F>(f), std::forward<Args>(args)...)) {}

  ~ScopedGuard() {
    func_();
  }

  // Non-copyable to avoid double execution
  ScopedGuard(const ScopedGuard&) = delete;
  ScopedGuard& operator=(const ScopedGuard&) = delete;

  // Movable
  ScopedGuard(ScopedGuard&&) = default;

private:
  std::function<void()> func_;
};

// Deduction helper (useful pre-C++17, harmless after), otherwise it's a bit verbose to use
// E.g. auto guard = make_scope_guard(cleanup, "resource1", 42);
template <typename F, typename... Args>
auto make_scoped_guard(F&& f, Args&&... args) {
  return ScopedGuard<F, Args...>(std::forward<F>(f), std::forward<Args>(args)...);
}

}  // namespace utils