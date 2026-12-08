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

#include "connections/implementation/flags/nearby_connections_feature_flags.h"
#include "gtest/gtest.h"
#include "internal/flags/nearby_flags.h"
#include "internal/platform/implementation/platform.h"
#include "internal/platform/implementation/wifi_direct.h"
#include "internal/platform/wifi_credential.h"
#include "internal/platform/wifi_direct.h"

namespace nearby {
namespace {

TEST(LinuxWifiDirectMediumTest, FactoryReturnsUnsupportedMedium) {
  auto medium = api::ImplementationPlatform::CreateWifiDirectMedium();
  ASSERT_NE(medium, nullptr);
  EXPECT_FALSE(medium->IsInterfaceValid());
  EXPECT_FALSE(medium->IsGOSupported());
  EXPECT_FALSE(medium->IsGCSupported());
  EXPECT_TRUE(medium->GetSupportedWifiDirectAuthTypes().empty());
  EXPECT_FALSE(medium->GetDynamicPortRange().has_value());

  WifiDirectCredentials credentials;
  credentials.SetDeviceName("test-peer");
  EXPECT_FALSE(medium->StartWifiDirect(&credentials));
  EXPECT_EQ(credentials.GetDeviceName(), "test-peer");
  EXPECT_FALSE(medium->StopWifiDirect());
  EXPECT_FALSE(medium->ConnectWifiDirect(credentials));
  EXPECT_FALSE(medium->DisconnectWifiDirect());
  EXPECT_EQ(medium->ListenForService(/*port=*/0), nullptr);
  EXPECT_EQ(medium->ConnectToService("127.0.0.1", 12345,
                                     /*cancellation_flag=*/nullptr),
            nullptr);
}

TEST(LinuxWifiDirectMediumTest, FeatureFlagDoesNotEnableWifiDirect) {
  auto& flags = NearbyFlags::GetInstance();
  flags.OverrideBoolFlagValue(connections::config_package_nearby::
                                  nearby_connections_feature::kEnableWifiDirect,
                              true);
  WifiDirectMedium medium;
  flags.ResetOverridedValues();

  ASSERT_TRUE(medium.IsValid());
  EXPECT_FALSE(medium.IsInterfaceValid());
  EXPECT_FALSE(medium.IsGOSupported());
  EXPECT_FALSE(medium.IsGCSupported());
  EXPECT_TRUE(medium.GetSupportedWifiDirectAuthTypes().empty());
  EXPECT_FALSE(medium.StartWifiDirect());
  EXPECT_FALSE(medium.ConnectWifiDirect(WifiDirectCredentials{}));
  EXPECT_FALSE(medium.ListenForService().IsValid());
}

}  // namespace
}  // namespace nearby
