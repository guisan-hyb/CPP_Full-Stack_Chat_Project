#ifndef TCPMGR_H
#define TCPMGR_H

#include <QTcpSocket>
#include "singleton.h"
#include "global.h"
#include <functional>
#include <QObject>
#include <QTimer>
#include "userdata.h"

class TcpMgr: public QObject, public Singleton<TcpMgr>, public std::enable_shared_from_this<TcpMgr>
{
    Q_OBJECT
    friend class Singleton<TcpMgr>;
public:
    enum class ConnectionState {
        Disconnected,
        Connecting,
        LoginPending,
        Online,
        Reconnecting
    };
    Q_ENUM(ConnectionState)

    ~TcpMgr();
    ConnectionState GetConnectionState() const;
    void Shutdown();

private:
    TcpMgr();
    void initHandlers();
    void handleMsg(ReqId id, int len, QByteArray data); // 根据ReqId进行回调
    void SetConnectionState(ConnectionState state);
    void StartHeartbeat();
    void StopHeartbeat();
    void SendHeartbeat();
    void HandleHeartbeatTimeout();
    void HandleLoginFailure(int error);
    void ScheduleReconnect();
    void AttemptReconnect();
    void StopReconnect();
    void SendChatLogin();

private:
    QTcpSocket _socket;
    QTimer _login_timer; // 等待聊天登录回包的超时定时器
    QTimer _heartbeat_timer;
    QTimer _heartbeat_timeout_timer;
    QTimer _reconnect_timer;
    QString _host;
    uint16_t _port;
    QByteArray _buffer;
    bool _b_recv_pending;
    bool _b_connected;
    bool _kicked;
    quint16 _message_id;
    quint16 _message_len;
    ServerInfo _server_info;
    ConnectionState _connection_state;
    int _heartbeat_miss_count;
    int _reconnect_attempt;
    bool _reconnecting_login;
    bool _can_auto_reconnect;
    bool _manual_disconnect;
    QMap<ReqId,std::function<void(ReqId id, int len, QByteArray data)>> _handlers;

public slots:
    void slot_tcp_connect(ServerInfo); // 与login_dialog中的信号相连
    void slot_send_data(ReqId reqId, QByteArray data);

signals:
    void sig_conn_success(bool b_success);
    void sig_send_data(ReqId reqId, QByteArray data);
    void sig_switch_chatDlg();
    void sig_login_failed(int);
    void sig_login_timeout(); // 聊天登录长时间收不到回包
    void sig_kicked_offline();
    void sig_conn_lost();
    void sig_connection_state_changed(ConnectionState state);
    void sig_reconnecting(int attempt, int delay_ms);
    void sig_reconnected();
    void sig_reconnect_failed(int error);
    void sig_user_search(std::shared_ptr<SearchInfo>);
    void sig_friend_apply(std::shared_ptr<AddFriendApply>);// 我 申请 对方 为好友的信号
    void sig_add_auth_friend(std::shared_ptr<AuthInfo>);// 对方 同意了，发送的信号
    void sig_auth_rsp(std::shared_ptr<AuthRsp>);// 对方申请我为好友，我同意了，会发送该信号
    void sig_text_chat_msg(std::shared_ptr<TextChatMsg> msg);
};

#endif // TCPMGR_H
