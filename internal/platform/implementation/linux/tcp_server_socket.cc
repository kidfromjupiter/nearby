// Copyright 2023 Google LLC
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     https://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include "internal/platform/implementation/linux/tcp_server_socket.h"

#include <poll.h>
#include <sys/socket.h>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <optional>
#include <string>

#include "internal/platform/cancellation_flag.h"
#include "internal/platform/system_clock.h"

namespace nearby::linux {
namespace {

bool IsCancelled(CancellationFlag* flag) {
  return flag != nullptr && flag->Cancelled();
}

bool WaitForConnect(int fd, absl::Time deadline, CancellationFlag* flag) {
  while (!IsCancelled(flag)) {
    const absl::Duration remaining = deadline - SystemClock::ElapsedRealtime();
    if (remaining <= absl::ZeroDuration()) return false;

    pollfd descriptor{.fd = fd, .events = POLLOUT, .revents = 0};
    const auto wait = std::min(remaining, absl::Milliseconds(50));
    const int wait_ms =
        absl::ToInt64Milliseconds(absl::Ceil(wait, absl::Milliseconds(1)));
    int result = poll(&descriptor, 1, wait_ms);
    if (result == 0 || (result < 0 && errno == EINTR)) continue;
    if (result < 0) return false;

    int error = 0;
    socklen_t length = sizeof(error);
    return getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &length) == 0 &&
           error == 0;
  }
  return false;
}

std::optional<TCPSocket> ConnectIpv4(in_addr ip, int port,
                                     CancellationFlag* flag,
                                     absl::Duration timeout) {
  if (port <= 0 || port > 65535 || IsCancelled(flag) ||
      timeout <= absl::ZeroDuration()) {
    return std::nullopt;
  }

  const absl::Time deadline = SystemClock::ElapsedRealtime() + timeout;
  const int fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
  if (fd < 0) return std::nullopt;
  TCPSocket connected_socket(fd);
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_port = htons(port);
  address.sin_addr = ip;
  const int result =
      connect(fd, reinterpret_cast<const sockaddr*>(&address), sizeof(address));
  if (result != 0 &&
      (errno != EINPROGRESS || !WaitForConnect(fd, deadline, flag))) {
    return std::nullopt;
  }
  if (IsCancelled(flag)) return std::nullopt;
  return connected_socket;
}

}  // namespace

std::optional<TCPSocket> TCPSocket::Connect(absl::string_view ip_address,
                                            int port, CancellationFlag* flag,
                                            absl::Duration timeout) {
  in_addr address{};
  if (inet_pton(AF_INET, std::string(ip_address).c_str(), &address) != 1) {
    return std::nullopt;
  }
  return ConnectIpv4(address, port, flag, timeout);
}

std::optional<TCPSocket> TCPSocket::Connect(const ServiceAddress& service,
                                            CancellationFlag* flag,
                                            absl::Duration timeout) {
  in_addr address{};
  if (service.address.size() != sizeof(address)) return std::nullopt;
  std::memcpy(&address, service.address.data(), sizeof(address));
  return ConnectIpv4(address, service.port, flag, timeout);
}

}  // namespace nearby::linux
