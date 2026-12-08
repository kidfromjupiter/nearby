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

#include <functional>
#include <string>
#include <thread>

#include "absl/time/clock.h"
#include "absl/time/time.h"
#include "gtest/gtest.h"
#include "internal/platform/cancellation_flag.h"
#include "internal/platform/system_clock.h"

namespace nearby::linux {
namespace {

TEST(TcpSocketTest, ConnectsToPackedAndTextIpv4Addresses) {
  std::string address = "127.0.0.1";
  auto listener = TCPServerSocket::Listen(std::ref(address), 0);
  ASSERT_TRUE(listener);
  const int port = listener->GetPort();
  ASSERT_GT(port, 0);
  ServiceAddress service{{127, 0, 0, 1}, static_cast<uint16_t>(port)};

  auto packed_socket = TCPSocket::Connect(service, nullptr);
  auto accepted_packed = packed_socket ? listener->Accept() : std::nullopt;
  auto text_socket = TCPSocket::Connect(address, port, nullptr);
  auto accepted_text = text_socket ? listener->Accept() : std::nullopt;
  listener->Close();

  EXPECT_TRUE(packed_socket);
  EXPECT_TRUE(accepted_packed);
  EXPECT_TRUE(text_socket);
  EXPECT_TRUE(accepted_text);
}

TEST(TcpSocketTest, RejectsInvalidAddressOrPort) {
  EXPECT_FALSE(TCPSocket::Connect(ServiceAddress{{127, 0, 0}, 80}, nullptr));
  EXPECT_FALSE(
      TCPSocket::Connect(ServiceAddress{std::vector<char>(16), 80}, nullptr));
  EXPECT_FALSE(TCPSocket::Connect("bad-ip", 80, nullptr));
  EXPECT_FALSE(TCPSocket::Connect("127.0.0.1", 0, nullptr));
}

TEST(TcpSocketTest, HandlesRefusedAndCancelledConnections) {
  std::string address = "127.0.0.1";
  auto listener = TCPServerSocket::Listen(std::ref(address), 0);
  ASSERT_TRUE(listener);
  const int port = listener->GetPort();
  ASSERT_GT(port, 0);

  CancellationFlag cancelled;
  cancelled.Cancel();
  EXPECT_FALSE(TCPSocket::Connect(address, port, &cancelled));
  listener->Close();
  EXPECT_FALSE(TCPSocket::Connect(address, port, nullptr));
}

TEST(TcpSocketTest, TimesOutAndCancelsWhileListenerBacklogIsFull) {
  std::string address = "127.0.0.1";
  // The Linux listener uses a zero backlog. One queued connection fills it.
  auto listener = TCPServerSocket::Listen(std::ref(address), 0);
  ASSERT_TRUE(listener);
  const int port = listener->GetPort();
  auto queued_socket = TCPSocket::Connect(address, port, nullptr);
  if (!queued_socket) {
    listener->Close();
    FAIL() << "Could not fill the listener backlog";
  }

  auto start = SystemClock::ElapsedRealtime();
  EXPECT_FALSE(
      TCPSocket::Connect(address, port, nullptr, absl::Milliseconds(40)));
  EXPECT_GE(SystemClock::ElapsedRealtime() - start, absl::Milliseconds(40));

  CancellationFlag flag;
  std::thread cancel([&flag] {
    absl::SleepFor(absl::Milliseconds(30));
    flag.Cancel();
  });
  start = SystemClock::ElapsedRealtime();
  EXPECT_FALSE(TCPSocket::Connect(address, port, &flag, absl::Seconds(5)));
  EXPECT_LT(SystemClock::ElapsedRealtime() - start, absl::Seconds(2));
  cancel.join();
  listener->Close();
}

}  // namespace
}  // namespace nearby::linux
