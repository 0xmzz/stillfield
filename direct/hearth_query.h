#pragma once
#include <atomic>
#include <cstdint>
#include <thread>
#include <vector>

namespace still {
// The worker never calls OpenGL or touches live scene objects. Publish only a
// complete immutable result. Projection and light weighting are done in GLES.
class HearthQuery {
public:
  static constexpr int width = 256, height = 512;
  using Bytes = std::vector<uint8_t>;
  void start() noexcept;
  const Bytes *result() const {
    return ready.load(std::memory_order_acquire) ? &basis : nullptr;
  }
  void stop() noexcept;
  ~HearthQuery() { stop(); }

private:
  std::thread worker;
  std::atomic<bool> ready{false}, cancel{false};
  Bytes basis;
};
} // namespace still
