#pragma once

#include "pico/mutex.h"
#include "pico/sem.h"

#include "utils/scoped_lock.h"
#include <cstdint>
#include <vector>

namespace utils {

struct Message {
  uint16_t message;
  uint16_t payload_size;
  void* payload;
};

class MessageQueue {
 private:
  size_t head_ = 0;
  size_t tail_ = 0;
  size_t queue_size_;
  std::vector<Message> queue_;
  mutex mtx_;
  semaphore get_semaphore_;
  semaphore add_semaphore_;

 public:
  MessageQueue(size_t queue_size) : queue_size_(queue_size), queue_(queue_size) {
    mutex_init(&mtx_);
    sem_init(&get_semaphore_, 0, static_cast<uint16_t>(queue_size));
    sem_init(&add_semaphore_, static_cast<uint16_t>(queue_size), static_cast<uint16_t>(queue_size));
  }
  Message getMessage() {
    sem_acquire_blocking(&get_semaphore_);
    utils::Lock lock(mtx_);
    sem_release(&add_semaphore_);
    size_t old_tail = tail_;
    tail_ = ++tail_ % queue_size_;
    return queue_[old_tail];
  }
  bool peekMessage(Message& message) {
    utils::Lock lock(mtx_);
    if (sem_available(&get_semaphore_) == 0) return false;
    message = queue_[tail_];
    return true;
  }
  bool postPriorityMessage(Message& message) {
    if (!sem_try_acquire(&add_semaphore_)) return false;
    utils::Lock lock(mtx_);
    sem_release(&get_semaphore_);
    tail_ = (tail_ == 0) ? (queue_size_ - 1) : --tail_;
    queue_[tail_] = message;
    return true;
  }
  void postPriorityMessageBlocking(Message& message) {
    sem_acquire_blocking(&add_semaphore_);
    utils::Lock lock(mtx_);
    sem_release(&get_semaphore_);
    tail_ = (tail_ == 0) ? (queue_size_ - 1) : --tail_;
    queue_[tail_] = message;
  }
  bool postMessage(Message& message) {
    if (!sem_try_acquire(&add_semaphore_)) return false;
    utils::Lock lock(mtx_);
    sem_release(&get_semaphore_);
    queue_[head_] = message;
    head_ = ++head_ % queue_size_;
    return true;
  }
  void postMessageBlocking(Message& message) {
    sem_acquire_blocking(&add_semaphore_);
    utils::Lock lock(mtx_);
    sem_release(&get_semaphore_);
    queue_[head_] = message;
    head_ = ++head_ % queue_size_;
  }
};

}  // namespace utils