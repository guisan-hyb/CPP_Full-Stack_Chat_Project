#include <QtTest>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>

#include "tcpmgr.h"

namespace {
constexpr quint16 kChatLoginReq = 1005;
constexpr quint16 kChatLoginRsp = 1006;
constexpr quint16 kHeartbeatReq = 1023;
constexpr quint16 kHeartbeatRsp = 1024;
constexpr int kTestUid = 10001;

class FakeChatServer : public QObject
{
public:
    explicit FakeChatServer(QObject* parent = nullptr) : QObject(parent)
    {
        connect(&_server, &QTcpServer::newConnection, this, [this]() {
            _client = _server.nextPendingConnection();
            _buffer.clear();
            connect(_client, &QTcpSocket::readyRead, this, [this]() {
                if (_client) {
                    _buffer.append(_client->readAll());
                    ProcessFrames();
                }
            });
            connect(_client, &QTcpSocket::disconnected, this, [this]() {
                _client = nullptr;
            });
        });
    }

    bool Start()
    {
        return _server.listen(QHostAddress::LocalHost, 0);
    }

    quint16 Port() const
    {
        return _server.serverPort();
    }

    void AbortClient()
    {
        if (_client) {
            _client->abort();
        }
    }

    int login_requests = 0;
    int heartbeat_requests = 0;

private:
    static QByteArray Frame(quint16 id, const QByteArray& body)
    {
        QByteArray block;
        QDataStream out(&block, QIODevice::WriteOnly);
        out.setByteOrder(QDataStream::BigEndian);
        out << id << static_cast<quint16>(body.size());
        block.append(body);
        return block;
    }

    void Send(quint16 id, const QJsonObject& json)
    {
        if (_client) {
            _client->write(Frame(id, QJsonDocument(json).toJson(QJsonDocument::Compact)));
            _client->flush();
        }
    }

    void ProcessFrames()
    {
        while (_buffer.size() >= 4) {
            QDataStream header(_buffer.left(4));
            header.setByteOrder(QDataStream::BigEndian);
            quint16 id = 0;
            quint16 len = 0;
            header >> id >> len;

            if (_buffer.size() < 4 + len) {
                return;
            }

            const QByteArray body = _buffer.mid(4, len);
            _buffer.remove(0, 4 + len);

            if (id == kChatLoginReq) {
                ++login_requests;
                const QJsonObject request = QJsonDocument::fromJson(body).object();
                QJsonObject response;
                response["error"] = 0;
                response["uid"] = request.value("uid").toInt();
                response["name"] = "heartbeat-test";
                response["nick"] = "heartbeat-test";
                response["email"] = "heartbeat-test@local";
                response["icon"] = "";
                response["sex"] = 0;
                response["token"] = request.value("token").toString();
                response["apply_list"] = QJsonArray();
                response["friend_list"] = QJsonArray();
                Send(kChatLoginRsp, response);
            } else if (id == kHeartbeatReq) {
                ++heartbeat_requests;
                const QJsonObject request = QJsonDocument::fromJson(body).object();
                QJsonObject response;
                response["error"] = 0;
                response["from_uid"] = request.value("from_uid").toInt();
                Send(kHeartbeatRsp, response);
            }
        }
    }

    QTcpServer _server;
    QTcpSocket* _client = nullptr;
    QByteArray _buffer;
};
}

class TcpHeartbeatTest : public QObject
{
    Q_OBJECT

private slots:
    void heartbeatPongAndAutomaticReconnect()
    {
        auto tcp = TcpMgr::GetInstance();
        tcp->Shutdown();

        FakeChatServer server;
        QVERIFY(server.Start());

        int initial_login_signals = 0;
        int reconnected_signals = 0;
        QObject::connect(tcp.get(), &TcpMgr::sig_conn_success, this,
                         [&](bool success) {
            if (!success) {
                return;
            }

            ++initial_login_signals;
            QJsonObject login;
            login["uid"] = kTestUid;
            login["token"] = "heartbeat-test-token";
            tcp->slot_send_data(
                ReqId::ID_CHAT_LOGIN,
                QJsonDocument(login).toJson(QJsonDocument::Compact));
        });
        QObject::connect(tcp.get(), &TcpMgr::sig_reconnected, this,
                         [&]() { ++reconnected_signals; });

        ServerInfo info;
        info.Host = "127.0.0.1";
        info.Port = QString::number(server.Port());
        info.Uid = kTestUid;
        info.Token = "heartbeat-test-token";
        tcp->slot_tcp_connect(info);

        QTRY_COMPARE_WITH_TIMEOUT(server.login_requests, 1, 3000);
        QTRY_COMPARE_WITH_TIMEOUT(
            static_cast<int>(tcp->GetConnectionState()),
            static_cast<int>(TcpMgr::ConnectionState::Online), 2000);

        // 客户端必须在登录成功后主动发出心跳，并处理服务端心跳响应。
        QTRY_VERIFY_WITH_TIMEOUT(server.heartbeat_requests >= 1, 7000);
        QTRY_COMPARE_WITH_TIMEOUT(
            static_cast<int>(tcp->GetConnectionState()),
            static_cast<int>(TcpMgr::ConnectionState::Online), 1000);

        const int beats_before_disconnect = server.heartbeat_requests;
        server.AbortClient();

        // 非主动断线应自动退避重连，并自行重新发送聊天登录。
        QTRY_COMPARE_WITH_TIMEOUT(server.login_requests, 2, 6000);
        QTRY_COMPARE_WITH_TIMEOUT(reconnected_signals, 1, 2000);
        QTRY_COMPARE_WITH_TIMEOUT(
            static_cast<int>(tcp->GetConnectionState()),
            static_cast<int>(TcpMgr::ConnectionState::Online), 1000);

        // 重连并重新登录成功后，心跳必须恢复，而不是停留在旧的 Online 状态。
        QTRY_VERIFY_WITH_TIMEOUT(
            server.heartbeat_requests > beats_before_disconnect, 7000);
        QCOMPARE(initial_login_signals, 1);

        tcp->Shutdown();
        QCOMPARE(static_cast<int>(tcp->GetConnectionState()),
                 static_cast<int>(TcpMgr::ConnectionState::Disconnected));
    }
};

QTEST_MAIN(TcpHeartbeatTest)
#include "tcp_heartbeat_test.moc"
