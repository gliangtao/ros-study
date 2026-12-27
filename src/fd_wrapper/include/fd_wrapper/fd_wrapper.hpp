// Copyright 2026 Liangtao Gao
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

// RAII file-descriptor wrapper: owns an OS file descriptor, closes it on
// destruction, transferable via move, non-copyable.
//
// Demonstrates the ament_cmake build path: this header is installed to
// include/fd_wrapper/ and linked via target_link_libraries + ament export.
#ifndef FD_WRAPPER__FD_WRAPPER_HPP_
#define FD_WRAPPER__FD_WRAPPER_HPP_

#include <unistd.h>

namespace fd_wrapper
{

/// Owns a single file descriptor. Copy is deleted; move transfers ownership.
class Fd
{
public:
  /// Takes ownership of \p fd. If \p fd < 0 the object is empty (no close on dtor).
  explicit Fd(int fd = -1) noexcept
  : fd_(fd) {}

  /// Non-copyable: a fd cannot have two owners.
  Fd(const Fd &) = delete;
  Fd & operator=(const Fd &) = delete;

  /// Move constructor: steals \p other's fd, leaves \p other empty.
  Fd(Fd && other) noexcept
  : fd_(other.fd_)
  {
    other.fd_ = -1;
  }

  /// Move assignment: closes any currently-owned fd, then steals \p other's.
  Fd & operator=(Fd && other) noexcept
  {
    if (this != &other) {
      close();
      fd_ = other.fd_;
      other.fd_ = -1;
    }
    return *this;
  }

  /// Closes the descriptor if owned. Idempotent.
  ~Fd() noexcept
  {
    close();
  }

  /// Close and invalidate. Safe to call on an empty wrapper.
  void close() noexcept
  {
    if (valid()) {
      ::close(fd_);
      fd_ = -1;
    }
  }

  /// True if this wrapper owns an open descriptor.
  bool valid() const noexcept {return fd_ >= 0;}

  /// Release ownership without closing; caller must close the returned fd.
  int release() noexcept
  {
    int raw = fd_;
    fd_ = -1;
    return raw;
  }

  /// Underlying descriptor, or -1 if empty. Does not transfer ownership.
  int get() const noexcept {return fd_;}

private:
  int fd_;
};

}  // namespace fd_wrapper

#endif  // FD_WRAPPER__FD_WRAPPER_HPP_
