#include "sharing/linux/app/application_controller.h"

#include <QApplication>
#include <QClipboard>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickWindow>

#include "gtest/gtest.h"

class ApplicationControllerTestPeer {
 public:
  static void AddOfferNotification(ApplicationController& controller,
                                   uint notification_id,
                                   qint64 share_target_id) {
    controller.notification_to_transfer_.insert(notification_id,
                                                share_target_id);
    controller.transfer_to_notification_.insert(share_target_id,
                                                notification_id);
  }

  static void InvokeAction(ApplicationController& controller,
                           uint notification_id, const QString& action) {
    controller.OnNotificationAction(notification_id, action);
  }

  static void Dismiss(ApplicationController& controller, uint notification_id) {
    controller.OnNotificationClosed(notification_id, /*reason=*/2);
  }

  static void DeliverOfferWithoutActions(ApplicationController& controller,
                                         qint64 share_target_id) {
    controller.actions_supported_ = false;
    controller.OnIncomingOffer(share_target_id, QStringLiteral("Peer"), 1, 100);
  }

  static bool HasNotification(const ApplicationController& controller,
                              uint notification_id) {
    return controller.notification_to_transfer_.contains(notification_id);
  }
};

int main(int argc, char** argv) {
  testing::InitGoogleTest(&argc, argv);
  // Destroy the application before Qt's global QML state is torn down.
  QApplication application(argc, argv);
  return RUN_ALL_TESTS();
}

namespace {

TEST(ApplicationControllerTest, ReceivedTextCopiesOnlyOnRequest) {
  ApplicationController controller(*qApp);
  QQmlEngine engine;
  engine.rootContext()->setContextProperty("appController", &controller);
  QQmlComponent component(&engine, QUrl("qrc:/IncomingShare.qml"));
  ASSERT_TRUE(component.isReady()) << component.errorString().toStdString();
  const QString first = QStringLiteral("  <b>hello</b>\n世界 🌍  ");
  const QString second =
      QStringLiteral("https://example.org/") + QString(4000, 'x');
  auto* clipboard = QApplication::clipboard();
  clipboard->setText("unchanged");
  std::unique_ptr<QObject> view(component.createWithInitialProperties({
      {"width", 340}, {"height", 480}, {"status", "kComplete"},
      {"isFinalStatus", true}, {"receivedTexts", QStringList{first, second}}}));
  ASSERT_NE(view, nullptr) << component.errorString().toStdString();
  QObject* body = view->findChild<QObject*>("receivedText");
  QObject* copy = view->findChild<QObject*>("copyText");
  QObject* next = view->findChild<QObject*>("nextText");
  ASSERT_TRUE(body && copy && next);
  EXPECT_EQ(body->property("text").toString(), first);
  EXPECT_TRUE(body->property("readOnly").toBool());
  EXPECT_EQ(clipboard->text(), "unchanged");
  ASSERT_TRUE(QMetaObject::invokeMethod(body, "select", Q_ARG(int, 5),
                                        Q_ARG(int, 10)));
  ASSERT_TRUE(QMetaObject::invokeMethod(body, "copy"));
  EXPECT_EQ(clipboard->text(), "hello");
  ASSERT_TRUE(QMetaObject::invokeMethod(copy, "clicked"));
  EXPECT_EQ(clipboard->text(), first);
  EXPECT_EQ(copy->property("text").toString(), "Copied!");
  ASSERT_TRUE(QMetaObject::invokeMethod(next, "clicked"));
  EXPECT_EQ(copy->property("text").toString(), "Copy");
  EXPECT_EQ(body->property("text").toString(), second);
  ASSERT_TRUE(QMetaObject::invokeMethod(copy, "clicked"));
  EXPECT_EQ(clipboard->text(), second);
  ASSERT_TRUE(view->setProperty("receivedTexts", QStringList{}));
  QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
  EXPECT_EQ(view->findChild<QObject*>("receivedText"), nullptr);
}

TEST(ApplicationControllerTest, NativeActionsRouteToTransfer) {
  ApplicationController controller(*qApp);
  qint64 accepted_target = 0;
  qint64 rejected_target = 0;
  QObject::connect(&controller, &ApplicationController::acceptRequested,
                   [&accepted_target](qint64 id) { accepted_target = id; });
  QObject::connect(&controller, &ApplicationController::rejectRequested,
                   [&rejected_target](qint64 id) { rejected_target = id; });

  ApplicationControllerTestPeer::AddOfferNotification(controller, 10, 101);
  ApplicationControllerTestPeer::InvokeAction(controller, 10,
                                              QStringLiteral("accept"));
  ApplicationControllerTestPeer::AddOfferNotification(controller, 11, 102);
  ApplicationControllerTestPeer::InvokeAction(controller, 11,
                                              QStringLiteral("decline"));

  EXPECT_EQ(accepted_target, 101);
  EXPECT_EQ(rejected_target, 102);
  EXPECT_FALSE(ApplicationControllerTestPeer::HasNotification(controller, 10));
  EXPECT_FALSE(ApplicationControllerTestPeer::HasNotification(controller, 11));
}

TEST(ApplicationControllerTest, DismissalDoesNotResolveTransfer) {
  ApplicationController controller(*qApp);
  int responses = 0;
  QObject::connect(&controller, &ApplicationController::acceptRequested,
                   [&responses](qint64) { ++responses; });
  QObject::connect(&controller, &ApplicationController::rejectRequested,
                   [&responses](qint64) { ++responses; });
  ApplicationControllerTestPeer::AddOfferNotification(controller, 20, 201);

  ApplicationControllerTestPeer::Dismiss(controller, 20);

  EXPECT_EQ(responses, 0);
  EXPECT_FALSE(ApplicationControllerTestPeer::HasNotification(controller, 20));
}

TEST(ApplicationControllerTest, DefaultActionShowsWindow) {
  ApplicationController controller(*qApp);
  QQuickWindow window;
  window.hide();
  controller.AttachWindow(&window);
  ApplicationControllerTestPeer::AddOfferNotification(controller, 30, 301);

  ApplicationControllerTestPeer::InvokeAction(controller, 30,
                                              QStringLiteral("default"));

  EXPECT_TRUE(window.isVisible());
}

TEST(ApplicationControllerTest, MissingNotificationActionsShowsWindow) {
  ApplicationController controller(*qApp);
  QQuickWindow window;
  window.hide();
  controller.AttachWindow(&window);

  ApplicationControllerTestPeer::DeliverOfferWithoutActions(controller, 401);

  EXPECT_TRUE(window.isVisible());
}

}  // namespace
