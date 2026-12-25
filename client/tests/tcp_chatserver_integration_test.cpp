#include <QtTest>
#include <QJsonDocument>
#include <QJsonObject>

#include "tcpmgr.h"

class ChatServerHeartbeatIntegrationTest : public QObject
{
    Q_OBJECT

private slots:
    void heartbeatKeepsRealServerSessionAlive()
    {
        bool portOk = false;
        const quint16 port =
            qEnvironmentVariableIntValue("CHAT_IT_PORT", &portOk);
        if (!portOk || port == 0) {
            QSKIP("Set CHAT_IT_PORT, CHAT_IT_UID and CHAT_IT_TOKEN to run");
        }

        bool uidOk = false;
        const int uid = qEnvironmentVariableIntValue("CHAT_IT_UID", &uidOk);
        const QString token = qEnvironmentVariable("CHAT_IT_TOKEN");
        QVERIFY(uidOk && uid > 0);
        QVERIFY(!token.isEmpty());

        auto tcp = TcpMgr::GetInstance();
        tcp->Shutdown();

        int login_sends = 0;
        int login_failures = 0;
        int reconnect_events = 0;
        QObject::connect(tcp.get(), &TcpMgr::sig_conn_success, this,
                         [&](bool success) {
            if (!success) {
                return;
            }

            ++login_sends;
            QJsonObject login;
            login["uid"] = uid;
            login["token"] = token;
            tcp->slot_send_data(
                ReqId::ID_CHAT_LOGIN,
                QJsonDocument(login).toJson(QJsonDocument::Compact));
        });
        QObject::connect(tcp.get(), &TcpMgr::sig_login_failed, this,
                         [&](int) { ++login_failures; });
        QObject::connect(tcp.get(), &TcpMgr::sig_reconnecting, this,
                         [&](int, int) { ++reconnect_events; });

        ServerInfo info;
        info.Host = "127.0.0.1";
        info.Port = QString::number(port);
        info.Uid = uid;
        info.Token = token;
        tcp->slot_tcp_connect(info);

        QTRY_COMPARE_WITH_TIMEOUT(
            static_cast<int>(tcp->GetConnectionState()),
            static_cast<int>(TcpMgr::ConnectionState::Online), 15000);

        // 服务端扫描周期为 45 秒。跨过首个扫描周期后仍在线，说明真实
        // ChatServer 收到了客户端周期心跳并刷新了会话活动时间。
        QTest::qWait(50000);
        QCOMPARE(static_cast<int>(tcp->GetConnectionState()),
                 static_cast<int>(TcpMgr::ConnectionState::Online));
        QCOMPARE(login_sends, 1);
        QCOMPARE(login_failures, 0);
        QCOMPARE(reconnect_events, 0);

        tcp->Shutdown();
    }
};

QTEST_MAIN(ChatServerHeartbeatIntegrationTest)
#include "tcp_chatserver_integration_test.moc"
