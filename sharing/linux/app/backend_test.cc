#include "sharing/linux/app/backend.h"

#include <cstdlib>
#include <memory>

#include <QCoreApplication>
#include <QEventLoop>
#include "gtest/gtest.h"
#include "sharing/attachment_container.h"
#include "sharing/transfer_metadata_builder.h"

class BackendTestPeer {
 public:
  static std::unique_ptr<Backend> Create(
      nearby::sharing::NearbySharingService& service,
      nearby::api::FastInitiationManager& fast_init_manager) {
    return std::unique_ptr<Backend>(
        new Backend(service, fast_init_manager,
                    /*receive_timeout_milliseconds=*/5000, nullptr));
  }

  static bool IsIdle(const Backend& backend) {
    return backend.active_mode_ == Backend::Mode::kNone;
  }

  static bool IsReceiving(const Backend& backend) {
    return backend.active_mode_ == Backend::Mode::kReceive;
  }

  static bool IsDiscovering(const Backend& backend) {
    return backend.active_mode_ == Backend::Mode::kDiscovery;
  }

  static bool IsReceiveTimerActive(const Backend& backend) {
    return backend.receive_timeout_timer_.isActive();
  }

  static bool IsMonitoringRequested(const Backend& backend) {
    return backend.monitoring_requested_;
  }

  static bool HasIncomingOfferTimer(const Backend& backend,
                                    int64_t share_target_id) {
    return backend.incoming_offer_timers_.contains(share_target_id);
  }

  static void ExpireReceiveWindow(Backend& backend) {
    backend.OnReceiveTimeout();
  }

  static void Sleep(Backend& backend, bool sleeping) {
    backend.OnPrepareForSleep(sleeping);
  }

  static void Power(Backend& backend, bool powered) {
    backend.OnAdapterPropertiesChanged("org.bluez.Adapter1",
                                       {{"Powered", powered}}, {});
  }

  static void ExpireRecovery(Backend& backend, int delay = 500) {
    ASSERT_TRUE(backend.scan_recovery_timer_.isActive());
    EXPECT_EQ(backend.scan_recovery_timer_.interval(), delay);
    backend.scan_recovery_timer_.stop();
    backend.MaybeStartFastInitiationScanning();
  }

  static bool RecoveryPending(Backend& backend) {
    return backend.scan_recovery_timer_.isActive();
  }

  static void ExpireIncomingOffer(Backend& backend, int64_t share_target_id) {
    backend.OnIncomingOfferTimeout(share_target_id);
  }
};

namespace {

class TestSharingService final : public nearby::sharing::NearbySharingService {
 public:
  void AddObserver(Observer*) override {}
  void RemoveObserver(Observer*) override {}
  void Shutdown(std::function<void(StatusCodes)> callback) override {
    callback(StatusCodes::kOk);
  }
  void RegisterSendSurface(
      nearby::sharing::TransferUpdateCallback*,
      nearby::sharing::ShareTargetDiscoveredCallback*, SendSurfaceState,
      nearby::sharing::Advertisement::BlockedVendorId, bool,
      absl::AnyInvocable<void(StatusCodes)> callback) override {
    send_registered_ = true;
    std::move(callback)(StatusCodes::kOk);
  }
  void UnregisterSendSurface(
      nearby::sharing::TransferUpdateCallback*,
      absl::AnyInvocable<void(StatusCodes)> callback) override {
    send_registered_ = false;
    std::move(callback)(StatusCodes::kOk);
  }
  void RegisterReceiveSurface(
      nearby::sharing::TransferUpdateCallback* callback, ReceiveSurfaceState,
      nearby::sharing::Advertisement::BlockedVendorId,
      absl::AnyInvocable<void(StatusCodes)> status_callback) override {
    receive_callback_ = callback;
    std::move(status_callback)(StatusCodes::kOk);
  }
  void UnregisterReceiveSurface(
      nearby::sharing::TransferUpdateCallback*,
      absl::AnyInvocable<void(StatusCodes)> callback) override {
    receive_callback_ = nullptr;
    std::move(callback)(StatusCodes::kOk);
  }
  void ClearForegroundReceiveSurfaces(
      absl::AnyInvocable<void(StatusCodes)> callback) override {
    receive_callback_ = nullptr;
    std::move(callback)(StatusCodes::kOk);
  }
  bool IsTransferring() const override { return false; }
  bool IsScanning() const override { return send_registered_; }
  bool IsBluetoothPresent() const override { return true; }
  bool IsBluetoothPowered() const override { return true; }
  bool IsExtendedAdvertisingSupported() const override { return true; }
  bool IsLanConnected() const override { return true; }
  std::string GetQrCodeUrl() const override { return {}; }
  void SendAttachments(int64_t,
                       std::unique_ptr<nearby::sharing::AttachmentContainer>,
                       std::function<void(StatusCodes)> callback) override {
    callback(StatusCodes::kOk);
  }
  void Accept(int64_t share_target_id,
              std::function<void(StatusCodes)> callback) override {
    ++accept_count_;
    last_accepted_target_ = share_target_id;
    callback(StatusCodes::kOk);
  }
  void Reject(int64_t share_target_id,
              std::function<void(StatusCodes)> callback) override {
    ++reject_count_;
    last_rejected_target_ = share_target_id;
    callback(StatusCodes::kOk);
  }
  void Cancel(int64_t, std::function<void(StatusCodes)> callback) override {
    callback(StatusCodes::kOk);
  }
  void InitiatePairing(
      int64_t, nearby::sharing::service::proto::BindingRequest::Type,
      absl::AnyInvocable<void(StatusCodes) &&> callback) override {
    std::move(callback)(StatusCodes::kOk);
  }
  void SetVisibility(
      nearby::sharing::proto::DeviceVisibility, absl::Duration,
      absl::AnyInvocable<void(StatusCodes) &&> callback) override {
    std::move(callback)(StatusCodes::kOk);
  }
  std::string Dump() const override { return {}; }
  nearby::sharing::NearbyShareSettings* GetSettings() override {
    return nullptr;
  }
  nearby::sharing::NearbyShareCertificateManager* GetCertificateManager()
      override {
    return nullptr;
  }
  nearby::sharing::AccountManager* GetAccountManager() override {
    return nullptr;
  }
  nearby::Clock& GetClock() override { std::abort(); }
  void SetAlternateServiceUuidForDiscovery(uint16_t) override {}
  nearby::sharing::SyncManager& sync_manager() override { std::abort(); }
  nearby::sharing::OutgoingTargetsManager& outgoing_targets_manager() override {
    std::abort();
  }
  void UpdateBackupSavePath(
      absl::string_view, absl::string_view,
      absl::AnyInvocable<void(StatusCodes)> callback) override {
    std::move(callback)(StatusCodes::kOk);
  }

  void FireReceiveTransferUpdate(
      const nearby::sharing::ShareTarget& target,
      const nearby::sharing::AttachmentContainer& attachments,
      const nearby::sharing::TransferMetadata& metadata) {
    ASSERT_NE(receive_callback_, nullptr);
    receive_callback_->OnTransferUpdate(target, attachments, metadata);
  }

  int accept_count() const { return accept_count_; }
  int reject_count() const { return reject_count_; }
  int64_t last_accepted_target() const { return last_accepted_target_; }
  int64_t last_rejected_target() const { return last_rejected_target_; }

 private:
  bool send_registered_ = false;
  nearby::sharing::TransferUpdateCallback* receive_callback_ = nullptr;
  int accept_count_ = 0;
  int reject_count_ = 0;
  int64_t last_accepted_target_ = 0;
  int64_t last_rejected_target_ = 0;
};

class TestFastInitiationManager final
    : public nearby::api::FastInitiationManager {
 public:
  int starts = 0;
  int stops = 0;
  bool unavailable = false;
  void StartAdvertising(nearby::api::FastInitBleBeacon::FastInitType,
                        std::function<void()> callback,
                        std::function<void(Error)>) override {
    if (callback) callback();
  }
  void StopAdvertising(std::function<void()> callback) override {
    if (callback) callback();
  }
  void StartScanning(std::function<void()> discovered_callback,
                     std::function<void()> not_discovered_callback,
                     std::function<void(Error)> error_callback) override {
    ++starts;
    if (unavailable) {
      error_callback(Error::kBluetoothRadioUnavailable);
      return;
    }
    discovered_callback_ = std::move(discovered_callback);
    not_discovered_callback_ = std::move(not_discovered_callback);
    error_callback_ = std::move(error_callback);
    is_scanning_ = true;
  }
  void StopScanning(std::function<void()> callback) override {
    ++stops;
    stopped_callback_ = std::move(callback);
    is_scanning_ = false;
  }
  bool IsAdvertising() override { return false; }
  bool IsScanning() override { return is_scanning_; }

  void FireDiscovered() { discovered_callback_(); }
  void FireNotDiscovered() { not_discovered_callback_(); }
  void FireError(Error error) { error_callback_(error); }
  void CompleteStop() {
    if (stopped_callback_) std::move(stopped_callback_)();
  }

 private:
  bool is_scanning_ = false;
  std::function<void()> discovered_callback_;
  std::function<void()> not_discovered_callback_;
  std::function<void()> stopped_callback_;
  std::function<void(Error)> error_callback_;
};

QCoreApplication& TestApplication() {
  static int argc = 1;
  static char application_name[] = "backend_test";
  static char* argv[] = {application_name, nullptr};
  static QCoreApplication application(argc, argv);
  return application;
}

void DrainEvents() {
  static_cast<void>(TestApplication());
  for (int i = 0; i < 4; ++i) {
    QCoreApplication::processEvents(QEventLoop::AllEvents);
  }
}

class BackendFastInitiationTest : public testing::Test {
 protected:
  void SetUp() override {
    static_cast<void>(TestApplication());
    backend_ = BackendTestPeer::Create(service_, fast_init_manager_);
  }

  void TearDown() override {
    backend_.reset();
    DrainEvents();
  }

  TestSharingService service_;
  TestFastInitiationManager fast_init_manager_;
  std::unique_ptr<Backend> backend_;
};

TEST_F(BackendFastInitiationTest, StartupScansWithoutReceiving) {
  EXPECT_TRUE(fast_init_manager_.IsScanning());
  EXPECT_TRUE(BackendTestPeer::IsIdle(*backend_));
  EXPECT_FALSE(BackendTestPeer::IsReceiveTimerActive(*backend_));
}

TEST_F(BackendFastInitiationTest, ResumeWaitsForStopAndDropsOldCallbacks) {
  fast_init_manager_.FireDiscovered();
  fast_init_manager_.FireError(nearby::api::FastInitiationManager::Error::kUnknown);
  BackendTestPeer::Sleep(*backend_, true);
  EXPECT_FALSE(fast_init_manager_.IsScanning());
  BackendTestPeer::Sleep(*backend_, false);
  BackendTestPeer::Sleep(*backend_, false);
  BackendTestPeer::ExpireRecovery(*backend_);
  EXPECT_EQ(fast_init_manager_.starts, 1);
  fast_init_manager_.CompleteStop();
  DrainEvents();
  EXPECT_EQ(fast_init_manager_.stops, 1);
  EXPECT_EQ(fast_init_manager_.starts, 2);
  EXPECT_TRUE(BackendTestPeer::IsIdle(*backend_));
  fast_init_manager_.FireDiscovered();
  DrainEvents();
  EXPECT_TRUE(BackendTestPeer::IsReceiving(*backend_));
}

TEST_F(BackendFastInitiationTest, ResumeRefreshesStaleScanAndRetries) {
  BackendTestPeer::Sleep(*backend_, false);
  fast_init_manager_.CompleteStop();
  DrainEvents();
  fast_init_manager_.unavailable = true;
  for (int delay : {500, 1000, 2000, 4000, 8000}) {
    BackendTestPeer::ExpireRecovery(*backend_, delay);
    DrainEvents();
    EXPECT_TRUE(BackendTestPeer::IsIdle(*backend_));
  }
  EXPECT_FALSE(BackendTestPeer::RecoveryPending(*backend_));
  EXPECT_TRUE(BackendTestPeer::IsMonitoringRequested(*backend_));
  fast_init_manager_.unavailable = false;
  BackendTestPeer::Power(*backend_, true);
  BackendTestPeer::ExpireRecovery(*backend_);
  EXPECT_TRUE(fast_init_manager_.IsScanning());
}

TEST_F(BackendFastInitiationTest, BluetoothToggleRestartsOnce) {
  BackendTestPeer::Power(*backend_, false);
  fast_init_manager_.CompleteStop();
  DrainEvents();
  EXPECT_FALSE(fast_init_manager_.IsScanning());
  BackendTestPeer::Power(*backend_, true);
  BackendTestPeer::Power(*backend_, true);
  BackendTestPeer::ExpireRecovery(*backend_);
  BackendTestPeer::Power(*backend_, true);
  EXPECT_FALSE(BackendTestPeer::RecoveryPending(*backend_));
  EXPECT_EQ(fast_init_manager_.starts, 2);
}

TEST_F(BackendFastInitiationTest, ResumeDuringFallbackKeepsMonitoring) {
  fast_init_manager_.StopScanning(nullptr);
  fast_init_manager_.FireError(
      nearby::api::FastInitiationManager::Error::kBluetoothRadioUnavailable);
  DrainEvents();
  ASSERT_TRUE(BackendTestPeer::IsReceiving(*backend_));
  BackendTestPeer::Sleep(*backend_, true);
  BackendTestPeer::Sleep(*backend_, false);
  BackendTestPeer::ExpireReceiveWindow(*backend_);
  DrainEvents();
  BackendTestPeer::ExpireRecovery(*backend_);
  EXPECT_TRUE(fast_init_manager_.IsScanning());
}

TEST_F(BackendFastInitiationTest, DelayedPowerOnShortensRetryDelay) {
  BackendTestPeer::Sleep(*backend_, false);
  fast_init_manager_.CompleteStop();
  DrainEvents();
  fast_init_manager_.unavailable = true;
  BackendTestPeer::ExpireRecovery(*backend_);
  DrainEvents();
  fast_init_manager_.unavailable = false;
  BackendTestPeer::Power(*backend_, true);
  BackendTestPeer::ExpireRecovery(*backend_);
  EXPECT_TRUE(fast_init_manager_.IsScanning());
}

TEST_F(BackendFastInitiationTest, RecoveryWaitsForReceiveWindow) {
  fast_init_manager_.FireDiscovered();
  DrainEvents();
  BackendTestPeer::Sleep(*backend_, true);
  fast_init_manager_.CompleteStop();
  DrainEvents();
  BackendTestPeer::Sleep(*backend_, false);
  BackendTestPeer::ExpireRecovery(*backend_);
  EXPECT_TRUE(BackendTestPeer::IsReceiving(*backend_));
  EXPECT_FALSE(fast_init_manager_.IsScanning());
  BackendTestPeer::ExpireReceiveWindow(*backend_);
  DrainEvents();
  EXPECT_TRUE(fast_init_manager_.IsScanning());
}

TEST_F(BackendFastInitiationTest, DiscoveryTakesOverPendingRecoveryStop) {
  BackendTestPeer::Sleep(*backend_, false);
  backend_->startDiscovery();
  fast_init_manager_.CompleteStop();
  DrainEvents();
  BackendTestPeer::Power(*backend_, true);
  EXPECT_TRUE(BackendTestPeer::IsDiscovering(*backend_));
  EXPECT_FALSE(BackendTestPeer::RecoveryPending(*backend_));
  EXPECT_EQ(fast_init_manager_.starts, 1);
}

TEST_F(BackendFastInitiationTest, ShutdownCancelsRecovery) {
  BackendTestPeer::Sleep(*backend_, false);
  backend_->shutdown();
  fast_init_manager_.CompleteStop();
  BackendTestPeer::Power(*backend_, true);
  DrainEvents();
  EXPECT_FALSE(BackendTestPeer::RecoveryPending(*backend_));
  EXPECT_EQ(fast_init_manager_.starts, 1);
}

TEST_F(BackendFastInitiationTest, PresenceOpensTimedReceiveWindow) {
  fast_init_manager_.FireDiscovered();
  DrainEvents();

  EXPECT_TRUE(BackendTestPeer::IsReceiving(*backend_));
  EXPECT_TRUE(BackendTestPeer::IsReceiveTimerActive(*backend_));
  EXPECT_TRUE(fast_init_manager_.IsScanning());
}

TEST_F(BackendFastInitiationTest,
       TimeoutRequiresSenderAbsenceBeforeAnotherWindow) {
  fast_init_manager_.FireDiscovered();
  DrainEvents();
  BackendTestPeer::ExpireReceiveWindow(*backend_);
  DrainEvents();
  ASSERT_TRUE(BackendTestPeer::IsIdle(*backend_));

  fast_init_manager_.FireDiscovered();
  DrainEvents();
  EXPECT_TRUE(BackendTestPeer::IsIdle(*backend_));

  fast_init_manager_.FireNotDiscovered();
  fast_init_manager_.FireDiscovered();
  DrainEvents();
  EXPECT_TRUE(BackendTestPeer::IsReceiving(*backend_));
}

TEST_F(BackendFastInitiationTest, SenderLossDoesNotCloseCurrentWindow) {
  fast_init_manager_.FireDiscovered();
  DrainEvents();
  fast_init_manager_.FireNotDiscovered();
  DrainEvents();

  EXPECT_TRUE(BackendTestPeer::IsReceiving(*backend_));
  EXPECT_TRUE(BackendTestPeer::IsReceiveTimerActive(*backend_));
}

TEST_F(BackendFastInitiationTest, IncomingOfferCancelsReceiveTimeout) {
  fast_init_manager_.FireDiscovered();
  DrainEvents();

  nearby::sharing::ShareTarget target;
  target.id = 1;
  auto attachments = nearby::sharing::AttachmentContainer::Builder().Build();
  service_.FireReceiveTransferUpdate(
      target, *attachments,
      nearby::sharing::TransferMetadataBuilder()
          .set_status(nearby::sharing::TransferMetadata::Status::
                          kAwaitingLocalConfirmation)
          .build());
  DrainEvents();

  EXPECT_TRUE(BackendTestPeer::IsReceiving(*backend_));
  EXPECT_FALSE(BackendTestPeer::IsReceiveTimerActive(*backend_));
  EXPECT_TRUE(BackendTestPeer::HasIncomingOfferTimer(*backend_, target.id));
}

TEST_F(BackendFastInitiationTest, AcceptCancelsIncomingOfferTimeout) {
  fast_init_manager_.FireDiscovered();
  DrainEvents();

  nearby::sharing::ShareTarget target;
  target.id = 11;
  auto attachments = nearby::sharing::AttachmentContainer::Builder().Build();
  service_.FireReceiveTransferUpdate(
      target, *attachments,
      nearby::sharing::TransferMetadataBuilder()
          .set_status(nearby::sharing::TransferMetadata::Status::
                          kAwaitingLocalConfirmation)
          .build());
  DrainEvents();

  backend_->accept(target.id);

  EXPECT_FALSE(BackendTestPeer::HasIncomingOfferTimer(*backend_, target.id));
  EXPECT_EQ(service_.accept_count(), 1);
  EXPECT_EQ(service_.last_accepted_target(), target.id);
  BackendTestPeer::ExpireIncomingOffer(*backend_, target.id);
  EXPECT_EQ(service_.reject_count(), 0);
}

TEST_F(BackendFastInitiationTest, IncomingOfferTimeoutRejectsExactlyOnce) {
  fast_init_manager_.FireDiscovered();
  DrainEvents();

  nearby::sharing::ShareTarget target;
  target.id = 12;
  auto attachments = nearby::sharing::AttachmentContainer::Builder().Build();
  service_.FireReceiveTransferUpdate(
      target, *attachments,
      nearby::sharing::TransferMetadataBuilder()
          .set_status(nearby::sharing::TransferMetadata::Status::
                          kAwaitingLocalConfirmation)
          .build());
  DrainEvents();

  BackendTestPeer::ExpireIncomingOffer(*backend_, target.id);
  BackendTestPeer::ExpireIncomingOffer(*backend_, target.id);

  EXPECT_FALSE(BackendTestPeer::HasIncomingOfferTimer(*backend_, target.id));
  EXPECT_EQ(service_.reject_count(), 1);
  EXPECT_EQ(service_.last_rejected_target(), target.id);
}

TEST_F(BackendFastInitiationTest, OnlyCompletedTextIsAvailableUntilHome) {
  using namespace nearby::sharing;
  fast_init_manager_.FireDiscovered();
  DrainEvents();
  ShareTarget target;
  target.id = 17;
  auto attachments = AttachmentContainer::Builder()
                         .AddFileAttachment(FileAttachment(
                             42, 1024, "photo.jpg", "image/jpeg",
                             service::proto::FileMetadata::IMAGE))
                         .AddTextAttachment(TextAttachment(
                             service::proto::TextMetadata::TEXT,
                             "  hello\n世界 🌍 ", "title", std::nullopt))
                         .AddTextAttachment(TextAttachment(
                             service::proto::TextMetadata::URL,
                             "https://example.org", "link", std::nullopt))
                         .Build();
  auto* model = backend_->transfers();
  const auto texts = [model]() {
    return model->data(model->index(0), ShareTransferModel::ReceivedTextsRole)
        .toStringList();
  };
  qint64 ready = 0;
  QObject::connect(backend_.get(), &Backend::receivedTextReady,
                   [&ready](qint64 id) { ready = id; });
  service_.FireReceiveTransferUpdate(
      target, *attachments,
      TransferMetadataBuilder()
          .set_status(TransferMetadata::Status::kAwaitingLocalConfirmation)
          .build());
  DrainEvents();
  EXPECT_TRUE(texts().isEmpty());
  EXPECT_EQ(ready, 0);
  service_.FireReceiveTransferUpdate(
      target, *attachments,
      TransferMetadataBuilder()
          .set_status(TransferMetadata::Status::kComplete)
          .build());
  attachments.reset();
  DrainEvents();
  EXPECT_EQ(ready, target.id);
  EXPECT_EQ(texts(), (QStringList{"  hello\n世界 🌍 ", "https://example.org"}));
  backend_->startReceive();
  EXPECT_TRUE(texts().isEmpty());
}

TEST_F(BackendFastInitiationTest, UnsuccessfulTransfersNeverExposeText) {
  using namespace nearby::sharing;
  auto attachments = AttachmentContainer::Builder()
                         .AddTextAttachment(TextAttachment(
                             service::proto::TextMetadata::TEXT,
                             "private", "title", std::nullopt))
                         .Build();
  ShareTarget target;
  target.id = 24;
  for (auto status : {TransferMetadata::Status::kFailed,
                      TransferMetadata::Status::kRejected,
                      TransferMetadata::Status::kCancelled}) {
    fast_init_manager_.FireNotDiscovered();
    fast_init_manager_.FireDiscovered();
    DrainEvents();
    service_.FireReceiveTransferUpdate(
        target, *attachments, TransferMetadataBuilder().set_status(status).build());
    DrainEvents();
    auto* model = backend_->transfers();
    EXPECT_TRUE(model->data(model->index(0), ShareTransferModel::ReceivedTextsRole)
                    .toStringList().isEmpty());
  }
}

TEST_F(BackendFastInitiationTest, FinalReceiveRestartsMonitoring) {
  fast_init_manager_.FireDiscovered();
  DrainEvents();

  nearby::sharing::ShareTarget target;
  target.id = 13;
  auto attachments = nearby::sharing::AttachmentContainer::Builder().Build();
  service_.FireReceiveTransferUpdate(
      target, *attachments,
      nearby::sharing::TransferMetadataBuilder()
          .set_status(nearby::sharing::TransferMetadata::Status::kComplete)
          .build());
  DrainEvents();

  EXPECT_TRUE(BackendTestPeer::IsIdle(*backend_));
  EXPECT_TRUE(BackendTestPeer::IsMonitoringRequested(*backend_));
  EXPECT_TRUE(fast_init_manager_.IsScanning());
}

TEST_F(BackendFastInitiationTest, DiscoveryStopsFastInitiationScanning) {
  backend_->startDiscovery();
  EXPECT_FALSE(fast_init_manager_.IsScanning());
  EXPECT_TRUE(BackendTestPeer::IsIdle(*backend_));

  fast_init_manager_.CompleteStop();
  DrainEvents();
  EXPECT_TRUE(BackendTestPeer::IsDiscovering(*backend_));

  backend_->startReceive();
  DrainEvents();
  EXPECT_TRUE(BackendTestPeer::IsIdle(*backend_));
  EXPECT_TRUE(fast_init_manager_.IsScanning());
}

TEST_F(BackendFastInitiationTest, ScanErrorUsesOneFallbackWindowThenIdles) {
  fast_init_manager_.StopScanning(nullptr);
  fast_init_manager_.FireError(
      nearby::api::FastInitiationManager::Error::kHardwareNotSupported);
  DrainEvents();

  ASSERT_TRUE(BackendTestPeer::IsReceiving(*backend_));
  EXPECT_TRUE(BackendTestPeer::IsReceiveTimerActive(*backend_));
  BackendTestPeer::ExpireReceiveWindow(*backend_);
  DrainEvents();

  EXPECT_TRUE(BackendTestPeer::IsIdle(*backend_));
  EXPECT_FALSE(BackendTestPeer::IsMonitoringRequested(*backend_));
  EXPECT_FALSE(fast_init_manager_.IsScanning());
}

}  // namespace
