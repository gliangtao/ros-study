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

// Translation unit for the fd_wrapper library.
//
// The header is header-only by design, but keeping a .cpp here exercises the
// ament_cmake library build path (add_library + target_link_libraries +
// install(EXPORT ...)) so the package builds and installs like a real ROS pkg.
#include "fd_wrapper/fd_wrapper.hpp"

namespace fd_wrapper
{
// Anchor symbol so the static/shared library is not empty.
const char * const kFdWrapperVersion = "0.1.0";
}  // namespace fd_wrapper
