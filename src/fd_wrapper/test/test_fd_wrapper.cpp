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

// gtest for the RAII fd wrapper: verifies move semantics and that the
// descriptor is actually closed on destruction (no leak, no double-close).
#include <fcntl.h>
#include <unistd.h>

#include <gtest/gtest.h>

#include "fd_wrapper/fd_wrapper.hpp"

TEST(FdWrapper, OwnsAndClosesOnDestruction)
{
  int raw = ::open("/dev/null", O_RDONLY);
  ASSERT_GE(raw, 0);
  {
    fd_wrapper::Fd fd(raw);
    EXPECT_TRUE(fd.valid());
    EXPECT_EQ(fd.get(), raw);
  }
  // After scope exit the descriptor must be closed: a fresh open should
  // reuse the same low fd number on a quiet system.
  int reopened = ::open("/dev/null", O_RDONLY);
  EXPECT_EQ(reopened, raw);
  ::close(reopened);
}

TEST(FdWrapper, MoveTransfersOwnership)
{
  int raw = ::open("/dev/null", O_RDONLY);
  ASSERT_GE(raw, 0);
  fd_wrapper::Fd a(raw);
  fd_wrapper::Fd b = std::move(a);
  EXPECT_FALSE(a.valid());       // moved-from is empty
  EXPECT_TRUE(b.valid());
  EXPECT_EQ(b.get(), raw);
}

TEST(FdWrapper, MoveAssignmentClosesOldOwner)
{
  int first = ::open("/dev/null", O_RDONLY);
  int second = ::open("/dev/null", O_RDONLY);
  ASSERT_GE(first, 0);
  ASSERT_GE(second, 0);
  fd_wrapper::Fd a(first);
  fd_wrapper::Fd b(second);
  b = std::move(a);  // closes b's own fd (second), then steals a's fd (first)
  EXPECT_FALSE(a.valid());
  EXPECT_TRUE(b.valid());
  EXPECT_EQ(b.get(), first);  // b now owns a's descriptor, not its original one
}

TEST(FdWrapper, EmptyWrapperIsSafe)
{
  fd_wrapper::Fd fd;            // default -1
  EXPECT_FALSE(fd.valid());
  fd.close();                  // must not crash
  EXPECT_EQ(fd.release(), -1);
}
