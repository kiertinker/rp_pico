#pragma once

#include "pico/mutex.h"

namespace utils {

class Lock {
 public:
  Lock(mutex& mtx) : mtx_(mtx) { mutex_enter_blocking(&mtx); }
  ~Lock() { mutex_exit(&mtx_); }
 private:
  mutex& mtx_;
};

}  // namespace utils