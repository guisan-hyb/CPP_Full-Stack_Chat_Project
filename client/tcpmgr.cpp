#include "tcpmgr.h"
#include <QAbstractSocket>
#include "usermgr.h"
#include <QJsonArray>

namespace {
constexpr int kHeartbeatIntervalMs = 5000;
constexpr int kHeartbeatResponseTimeoutMs = 10000;
constexpr int kMaxHeartbeatMisses = 2;
constexpr int kInitialReconnectDelayMs = 1000;
constexpr int kMaxReconnectDelayMs = 30000;

bool IsRetryableLoginError(int error)
{
    // RPC、数据库或分布式锁失败可在网络恢复后重试；Token/UID 错误需要用户重新认证。
    return error == 1002 || error == 1014 || error == 1016;
}
}

TcpMgr::~TcpMgr()
{

}

TcpMgr::TcpMgr()
    : _host(""), _port(0), _b_recv_pending(false), _b_connected(false), _kicked(false),
      _message_id(0), _message_len(0), _connection_state(ConnectionState::Disconnected),
      _heartbeat_miss_count(0), _reconnect_attempt(0), _reconnecting_login(false),
      _can_auto_reconnect(false), _manual_disconnect(false)
{
    QObject::connect(&_socket,&QTcpSocket::connected,this,[this](){
        _b_connected = true;
        qDebug()<<"Connected to server!";

        if (_connection_state == ConnectionState::Reconnecting || _reconnecting_login) {
            _reconnecting_login = true;
            SetConnectionState(ConnectionState::LoginPending);
            SendChatLogin();
        } else {
            SetConnectionState(ConnectionState::LoginPending);
            emit sig_conn_success(true);// 初始连接由登录界面发送聊天登录请求
        }
    });

    QObject::connect(&_socket,&QTcpSocket::readyRead,this,[this](){
        _buffer.append(_socket.readAll());

        forever{
            if(!_b_recv_pending){
                if(_buffer.size() < 4) return;

                QDataStream s(&_buffer,QIODevice::ReadOnly);
                s>>_message_id>>_message_len;

                _buffer.remove(0,4);// 移除包头

                qDebug()<<"message_id: "<<_message_id<<" "<<"message_len: "<<_message_len;
            }

            if(_buffer.size() < _message_len){
                _b_recv_pending = true;
                return;
            }

            QByteArray messageBody = _buffer.left(_message_len);
            _buffer.remove(0,_message_len);
            _b_recv_pending = false;

            qDebug()<<"receive body msg is: "<<messageBody;

            // 调用注册的回调函数，处理包体信息
            handleMsg(ReqId(_message_id),_message_len,messageBody);
        }
    });

    // 处理错误
    QObject::connect(&_socket, QOverload<QAbstractSocket::SocketError>::of(&QTcpSocket::errorOccurred), [this](QAbstractSocket::SocketError socketError) {
        qDebug() << "socket error:" << socketError << _socket.errorString();
        // 连接出错时通知登录界面，别让按钮一直卡在禁用状态
        _login_timer.stop();

        if (_manual_disconnect || _kicked) {
            return;
        }

        if (_connection_state == ConnectionState::Online ||
            _connection_state == ConnectionState::Reconnecting ||
            _reconnecting_login) {
            ScheduleReconnect();
            return;
        }

        if (!_b_connected) {
            SetConnectionState(ConnectionState::Disconnected);
            emit sig_conn_success(false);
        }
    });

    // 聊天登录超时保护：服务端不回包时也要让界面能提示并恢复
    _login_timer.setSingleShot(true);
    _login_timer.setInterval(10000);// 10秒
    QObject::connect(&_login_timer,&QTimer::timeout,this,[this](){
        qDebug()<<"wait ID_CHAT_LOGIN_RSP timeout";
        _login_timer.stop();

        if (_reconnecting_login) {
            emit sig_reconnect_failed(ErrorCodes::ERR_NETWORK);
            _socket.abort();
            ScheduleReconnect();
            return;
        }

        SetConnectionState(ConnectionState::Disconnected);
        _socket.abort();
        emit sig_login_timeout();
    });

    _heartbeat_timer.setInterval(kHeartbeatIntervalMs);
    _heartbeat_timer.setTimerType(Qt::CoarseTimer);
    QObject::connect(&_heartbeat_timer, &QTimer::timeout, this, [this]() {
        SendHeartbeat();
    });

    _heartbeat_timeout_timer.setSingleShot(true);
    _heartbeat_timeout_timer.setInterval(kHeartbeatResponseTimeoutMs);
    QObject::connect(&_heartbeat_timeout_timer, &QTimer::timeout, this, [this]() {
        HandleHeartbeatTimeout();
    });

    _reconnect_timer.setSingleShot(true);
    QObject::connect(&_reconnect_timer, &QTimer::timeout, this, [this]() {
        AttemptReconnect();
    });

    // 处理连接断开
    QObject::connect(&_socket,&QTcpSocket::disconnected,[this](){
        qDebug()<<"Disconnected from server";
        _login_timer.stop();
        StopHeartbeat();
        _buffer.clear();
        _b_recv_pending = false;
        _message_id = 0;
        _message_len = 0;

        const bool was_connected = _b_connected;
        _b_connected = false;

        if (_kicked || _manual_disconnect) {
            SetConnectionState(ConnectionState::Disconnected);
            return;
        }

        if (_can_auto_reconnect || _reconnecting_login ||
            _connection_state == ConnectionState::Reconnecting) {
            ScheduleReconnect();
            return;
        }

        SetConnectionState(ConnectionState::Disconnected);
        if (was_connected) {
            emit sig_conn_lost();
        }
    });

    //连接发送信号用来发送数据，期望在任何地方发送信号就会调用写数据的槽函数
    QObject::connect(this,&TcpMgr::sig_send_data,this,&TcpMgr::slot_send_data);

    // 注册回调
    initHandlers();
}

void TcpMgr::initHandlers()
{
    //auto self = shared_from_this();
    // 细节：为什么这里不用这句话，让lambda捕获self呢？
    // 因为要使用shared_from_this的前提是这个类要构造完全，
    // 由于我们在构造函数里调用initHandlers,所以这个类没构造完

    _handlers[ReqId::ID_CHAT_LOGIN_RSP] = [this](ReqId id, int len, QByteArray data){
        _login_timer.stop();// 收到登录回包，取消超时等待
        qDebug()<<"handle id is: "<<id<<", data is: "<<data;
        QJsonDocument jsonDoc = QJsonDocument::fromJson(data);

        // 是否转换成功
        if(jsonDoc.isNull() || !jsonDoc.isObject()){
            qDebug()<<"Failed to create QJsonDocument";
            HandleLoginFailure(ErrorCodes::ERR_JSON);
            return;
        }

        QJsonObject jsonObj = jsonDoc.object();
        if(!jsonObj.contains("error")){
            int err = ErrorCodes::ERR_JSON;
            qDebug() << "Login Failed, err is Json Parse Err" << err ;
            HandleLoginFailure(err);
            return;
        }

        int err = jsonObj["error"].toInt();
        if(err != ErrorCodes::SUCCESS){
            qDebug()<<"Login failed, err is: "<<err;
            HandleLoginFailure(err);
            return;
        }

        const bool was_reconnecting = _reconnecting_login;
        auto uid = jsonObj["uid"].toInt();
        auto name = jsonObj["name"].toString();
        auto nick = jsonObj["nick"].toString();
        auto icon = jsonObj["icon"].toString();
        auto sex = jsonObj["sex"].toInt();
        auto user_info = std::make_shared<UserInfo>(uid, name, nick, icon, sex);

        UserMgr::GetInstance()->SetUserInfo(user_info);
        UserMgr::GetInstance()->SetToken(jsonObj["token"].toString());

        // 重连时保留已经加载的界面数据，避免追加出重复的好友和申请项。
        if (!was_reconnecting) {
            if(jsonObj.contains("apply_list")){
                UserMgr::GetInstance()->AppendApplyList(jsonObj["apply_list"].toArray());
            }

            if(jsonObj.contains("friend_list")){
                UserMgr::GetInstance()->AppendFriendList(jsonObj["friend_list"].toArray());
            }
        }

        _reconnecting_login = false;
        _can_auto_reconnect = true;
        _reconnect_attempt = 0;
        _manual_disconnect = false;
        _kicked = false;
        SetConnectionState(ConnectionState::Online);
        StartHeartbeat();

        if (was_reconnecting) {
            emit sig_reconnected();
        } else {
            emit sig_switch_chatDlg();
        }
    };

    // 查找用户的回包：
    // 之前这里注册的 id 写成了 ID_ADD_FRIEND_RSP(1010)，而服务端回的是 ID_SEARCH_USER_RSP(1008)，
    // 客户端查不到对应的处理函数，就丢掉了回包(日志里的 "not found id [ 1008 ] to handle")，
    // 于是界面一直停在加载动画上。
    _handlers[ReqId::ID_SEARCH_USER_RSP] = [this](ReqId id, int len,QByteArray data){
        Q_UNUSED(len);
        qDebug()<<"handle id is: "<<id<<", data is: "<<data;
        QJsonDocument jsonDoc = QJsonDocument::fromJson(data);

        // 是否转换成功
        if(jsonDoc.isNull()){
            qDebug()<<"Failed to create QJsonDocument";
            emit sig_user_search(nullptr);
            return;
        }

        QJsonObject jsonObj = jsonDoc.object();
        // 服务端没查到用户(或请求有问题)时会带上非 0 的 error，这时按“没找到”处理
        int err = jsonObj.contains("error") ? jsonObj["error"].toInt() : ErrorCodes::ERR_JSON;
        if(err != ErrorCodes::SUCCESS){
            qDebug()<<"Search user failed, err is: "<<err;
            emit sig_user_search(nullptr);
            return;
        }

        auto search_info = std::make_shared<SearchInfo>(jsonObj["uid"].toInt(),jsonObj["name"].toString(),
                                                        jsonObj["nick"].toString(),jsonObj["desc"].toString(),
                                                        jsonObj["sex"].toInt(),jsonObj["icon"].toString());
        // 服务端理论上不会回没有 uid 的“成功”包，这里再兜一层，避免弹出空白的结果框
        if(search_info->_uid <= 0){
            qDebug()<<"Search user rsp has no valid uid";
            emit sig_user_search(nullptr);
            return;
        }

        emit sig_user_search(search_info);
    };

    _handlers[ReqId::ID_ADD_FRIEND_RSP] = [this](ReqId id,int len,QByteArray data){
        Q_UNUSED(len);
        qDebug()<<"handle id is: "<<id<<" data is: "<<data;
        // 将QByteArray转换为QJsonDocument
        QJsonDocument jsonDoc = QJsonDocument::fromJson(data);

        // 检查是否转换成功
        if(jsonDoc.isNull()){
            qDebug()<<"Failed to creat QJsonDocument";
            return;
        }

        QJsonObject jsonObj = jsonDoc.object();

        if(!jsonObj.contains("error")){
            int err = ErrorCodes::ERR_JSON;
            qDebug()<<"Add Friend Failed, err is Json Parse Err: "<<err;
            return;
        }

        int err = jsonObj["error"].toInt();
        if(err!=ErrorCodes::SUCCESS){
            qDebug()<<"Add Friend Failed, err is: "<<err;
            return;
        }

        qDebug()<<"Add Friend Success";
    };

    _handlers[ReqId::ID_NOTIFY_ADD_FRIEND_REQ] = [this](ReqId id,int len,QByteArray data){
        Q_UNUSED(len);
        qDebug()<<"handle id is: "<<id<<" data is: "<<data;
        QJsonDocument jsonDoc = QJsonDocument::fromJson(data);

        if(jsonDoc.isNull()){
            qDebug()<<"Failed to create QJsonDocument";
            return;
        }

        QJsonObject jsonObj = jsonDoc.object();

        if(!jsonObj.contains("error")){
            int err = ErrorCodes::ERR_JSON;
            qDebug()<<"notify add friend req failed"<<err;
            emit sig_user_search(nullptr);
            return;
        }

        int err = jsonObj["error"].toInt();
        if(err!=ErrorCodes::SUCCESS){
            qDebug()<<"notify add friend req failed"<<err;
            emit sig_user_search(nullptr);
            return;
        }

        int from_uid = jsonObj["applyuid"].toInt();
        QString name = jsonObj["name"].toString();
        QString desc = jsonObj["desc"].toString();
        QString icon = jsonObj["icon"].toString();
        QString nick = jsonObj["nick"].toString();
        int sex = jsonObj["sex"].toInt();

        auto apply_info = std::make_shared<AddFriendApply>(from_uid,name,desc,icon,nick,sex);

        emit sig_friend_apply(apply_info);
        qDebug()<<"notify add friend req success";
    };

    _handlers[ReqId::ID_NOTIFY_AUTH_FRIEND_REQ] = [this](ReqId id,int len, QByteArray data){
        Q_UNUSED(len);
        qDebug()<<"handle id is: "<<id<<" data is: "<<data;
        QJsonDocument jsonDoc = QJsonDocument::fromJson(data);

        if(jsonDoc.isNull()){
            qDebug()<<"Failed to create QJsonDocument";
            return;
        }

        QJsonObject jsonObj = jsonDoc.object();
        if(!jsonObj.contains("error")){
            int err = ErrorCodes::ERR_JSON;
            qDebug()<<"notify authen friend req failed "<<err;
            return;
        }

        int err = jsonObj["error"].toInt();
        if(err!=ErrorCodes::SUCCESS){
            qDebug()<<"Auth Friend Failed, err is: "<<err;
            return;
        }

        int from_uid = jsonObj["from_uid"].toInt();
        QString name = jsonObj["name"].toString();
        QString nick = jsonObj["nick"].toString();
        QString icon = jsonObj["icon"].toString();
        int sex = jsonObj["sex"].toInt();

        auto auth_info = std::make_shared<AuthInfo>(from_uid,name,nick,icon,sex);

        emit sig_add_auth_friend(auth_info);
    };

    _handlers[ReqId::ID_AUTH_FRIEND_RSP] = [this](ReqId id,int len, QByteArray data){
        Q_UNUSED(len);
        qDebug()<<"handle id is: "<<id<<" data is: "<<data;
        QJsonDocument jsonDoc = QJsonDocument::fromJson(data);

        if(jsonDoc.isNull()){
            qDebug()<<"Failed to create QJsonDocument";
            return;
        }

        QJsonObject jsonObj = jsonDoc.object();
        if(!jsonObj.contains("error")){
            int err = ErrorCodes::ERR_JSON;
            qDebug()<<"auth friend rsp failed "<<err;
            return;
        }

        int err = jsonObj["error"].toInt();
        if(err!=ErrorCodes::SUCCESS){
            qDebug()<<"Auth Friend Failed, err is: "<<err;
            return;
        }

        auto name = jsonObj["name"].toString();
        auto nick = jsonObj["nick"].toString();
        auto icon = jsonObj["icon"].toString();
        auto sex = jsonObj["sex"].toInt();
        auto uid = jsonObj["uid"].toInt();
        auto rsp = std::make_shared<AuthRsp>(uid,name,nick,icon,sex);

        emit sig_auth_rsp(rsp);

        qDebug()<<"Auth Friend Success";
    };

    _handlers[ID_TEXT_CHAT_MSG_RSP] = [this](ReqId id,int len,QByteArray data){
        Q_UNUSED(len);
        qDebug()<<"handle id is: "<<id<<" data is: "<<data<<Qt::endl;
        QJsonDocument jsonDoc = QJsonDocument::fromJson(data);

        if(jsonDoc.isNull()){
            qDebug()<<"Failed to create QJsonDocument";
            return;
        }

        QJsonObject jsonObj = jsonDoc.object();

        if(!jsonObj.contains("error")){
            int err = ErrorCodes::ERR_JSON;
            qDebug()<<"Chat Msg Rsp Failed, err is Json Parse Err: "<<err;
            return;
        }

        int err = jsonObj["error"].toInt();
        if(err!=ErrorCodes::SUCCESS){
            qDebug()<<"Chat Msg Rsp Failed, err is: "<<err;
            return;
        }

        qDebug()<<"Receive Text Chat Rsp Success";
        // ui设置送达等标记 todo...
    };

    _handlers[ID_NOTIFY_TEXT_CHAT_MSG_REQ] = [this](ReqId id,int len,QByteArray data){
        Q_UNUSED(len);
        qDebug() << "handle id is " << id << " data is " << data;
        // 将QByteArray转换为QJsonDocument
        QJsonDocument jsonDoc = QJsonDocument::fromJson(data);

        // 检查转换是否成功
        if (jsonDoc.isNull()) {
            qDebug() << "Failed to create QJsonDocument.";
            return;
        }

        QJsonObject jsonObj = jsonDoc.object();

        if (!jsonObj.contains("error")) {
            int err = ErrorCodes::ERR_JSON;
            qDebug() << "Notify Chat Msg Failed, err is Json Parse Err" << err;
            return;
        }

        int err = jsonObj["error"].toInt();
        if (err != ErrorCodes::SUCCESS) {
            qDebug() << "Notify Chat Msg Failed, err is " << err;
            return;
        }

        qDebug() << "Receive Text Chat Notify Success " ;
        auto msg_ptr = std::make_shared<TextChatMsg>(jsonObj["from_uid"].toInt(),
                                                     jsonObj["to_uid"].toInt(),jsonObj["text_array"].toArray());
        emit sig_text_chat_msg(msg_ptr);
    };

    _handlers[ReqId::ID_NOTIFY_OFF_LINE_REQ] = [this](ReqId id, int len, QByteArray data) {
        Q_UNUSED(len);
        qDebug() << "handle id is " << id << " data is " << data;

        QJsonDocument jsonDoc = QJsonDocument::fromJson(data);
        if (jsonDoc.isNull() || !jsonDoc.isObject()) {
            qWarning() << "Failed to parse offline notification";
            return;
        }

        QJsonObject jsonObj = jsonDoc.object();
        if (!jsonObj.contains("error") ||
            jsonObj["error"].toInt() != ErrorCodes::SUCCESS) {
            qWarning() << "Invalid offline notification:" << jsonObj;
            return;
        }

        if (_kicked) {
            return;
        }

        _kicked = true;
        _can_auto_reconnect = false;
        StopHeartbeat();
        StopReconnect();
        emit sig_kicked_offline();
    };

    _handlers[ReqId::ID_HEARTBEAT_RSP] = [this](ReqId id, int len, QByteArray data) {
        Q_UNUSED(id);
        Q_UNUSED(len);

        if (_connection_state != ConnectionState::Online) {
            return;
        }

        QJsonDocument jsonDoc = QJsonDocument::fromJson(data);
        if (jsonDoc.isNull() || !jsonDoc.isObject()) {
            qWarning() << "Invalid heartbeat response: failed to parse JSON";
            return;
        }

        const QJsonObject jsonObj = jsonDoc.object();
        if (jsonObj.value("error").toInt(-1) != ErrorCodes::SUCCESS) {
            qWarning() << "Heartbeat failed:" << jsonObj;
            return;
        }

        if (jsonObj.contains("from_uid") &&
            jsonObj.value("from_uid").toInt() != UserMgr::GetInstance()->GetUid()) {
            qWarning() << "Heartbeat UID mismatch:" << jsonObj.value("from_uid").toInt();
            return;
        }

        _heartbeat_timeout_timer.stop();
        _heartbeat_miss_count = 0;
    };
}

void TcpMgr::handleMsg(ReqId id, int len, QByteArray data)
{
    auto it = _handlers.find(id);
    if(it == _handlers.end()){
        qDebug()<< "not found id ["<< id << "] to handle";
        return ;
    }

    it.value()(id,len,data);
}

void TcpMgr::slot_tcp_connect(ServerInfo si)
{
    qDebug()<<"receive tcp connect signal";
    qDebug()<<"Connecting to server...";

    // 新手动登录必须取消旧的退避任务和心跳，不能让旧连接的状态污染新会话。
    _manual_disconnect = true;
    _socket.abort();
    StopHeartbeat();
    StopReconnect();
    _login_timer.stop();

    _host = si.Host;
    _port = static_cast<uint16_t>(si.Port.toUInt());
    _server_info = si;
    _buffer.clear();
    _b_recv_pending = false;
    _b_connected = false;
    _kicked = false;
    _reconnecting_login = false;
    _can_auto_reconnect = false;
    _reconnect_attempt = 0;
    _manual_disconnect = false;
    SetConnectionState(ConnectionState::Connecting);
    _socket.connectToHost(_host,_port);
}

TcpMgr::ConnectionState TcpMgr::GetConnectionState() const
{
    return _connection_state;
}

void TcpMgr::SetConnectionState(ConnectionState state)
{
    if (_connection_state == state) {
        return;
    }

    _connection_state = state;
    qDebug() << "connection state changed to" << static_cast<int>(state);
    emit sig_connection_state_changed(state);
}

void TcpMgr::StartHeartbeat()
{
    StopHeartbeat();
    if (_connection_state != ConnectionState::Online) {
        return;
    }

    _heartbeat_miss_count = 0;
    _heartbeat_timer.start();
    qDebug() << "heartbeat started, interval:" << kHeartbeatIntervalMs << "ms";
}

void TcpMgr::StopHeartbeat()
{
    _heartbeat_timer.stop();
    _heartbeat_timeout_timer.stop();
    _heartbeat_miss_count = 0;
}

void TcpMgr::SendHeartbeat()
{
    if (_connection_state != ConnectionState::Online ||
        _socket.state() != QAbstractSocket::ConnectedState) {
        return;
    }

    // 上一次心跳还在等待响应时不叠加发送，避免把网络变慢误判成多个独立失败。
    if (_heartbeat_timeout_timer.isActive()) {
        return;
    }

    QJsonObject jsonObj;
    jsonObj["from_uid"] = UserMgr::GetInstance()->GetUid();
    const QByteArray payload = QJsonDocument(jsonObj).toJson(QJsonDocument::Compact);

    slot_send_data(ReqId::ID_HEART_BEAT_REQ, payload);
    if (_socket.state() == QAbstractSocket::ConnectedState) {
        _heartbeat_timeout_timer.start();
    }
}

void TcpMgr::HandleHeartbeatTimeout()
{
    if (_connection_state != ConnectionState::Online) {
        return;
    }

    ++_heartbeat_miss_count;
    qWarning() << "heartbeat response timeout, consecutive misses:"
               << _heartbeat_miss_count;

    if (_heartbeat_miss_count < kMaxHeartbeatMisses) {
        return;
    }

    emit sig_reconnect_failed(ErrorCodes::ERR_NETWORK);
    StopHeartbeat();
    SetConnectionState(ConnectionState::Reconnecting);
    _reconnecting_login = true;
    _socket.abort();
    ScheduleReconnect();
}

void TcpMgr::HandleLoginFailure(int error)
{
    if (_reconnecting_login) {
        emit sig_reconnect_failed(error);
        _reconnecting_login = false;

        if (IsRetryableLoginError(error)) {
            SetConnectionState(ConnectionState::Reconnecting);
            _socket.abort();
            ScheduleReconnect();
        } else {
            _can_auto_reconnect = false;
            _manual_disconnect = true;
            StopReconnect();
            StopHeartbeat();
            SetConnectionState(ConnectionState::Disconnected);
            _socket.abort();
            _manual_disconnect = false;
        }
        return;
    }

    SetConnectionState(ConnectionState::Disconnected);
    emit sig_login_failed(error);
}

void TcpMgr::ScheduleReconnect()
{
    if (_manual_disconnect || _kicked || !_can_auto_reconnect) {
        return;
    }

    StopHeartbeat();
    SetConnectionState(ConnectionState::Reconnecting);
    if (_reconnect_timer.isActive()) {
        return;
    }

    const int exponent = qMin(_reconnect_attempt, 5);
    const int delay = qMin(kMaxReconnectDelayMs,
                           kInitialReconnectDelayMs * (1 << exponent));
    ++_reconnect_attempt;
    _reconnect_timer.start(delay);
    qWarning() << "schedule reconnect attempt" << _reconnect_attempt
               << "after" << delay << "ms";
    emit sig_reconnecting(_reconnect_attempt, delay);
}

void TcpMgr::AttemptReconnect()
{
    if (_manual_disconnect || _kicked || !_can_auto_reconnect) {
        return;
    }

    qDebug() << "reconnect attempt" << _reconnect_attempt
             << "to" << _host << _port;
    _buffer.clear();
    _b_recv_pending = false;
    _message_id = 0;
    _message_len = 0;
    _b_connected = false;
    _reconnecting_login = false;
    SetConnectionState(ConnectionState::Reconnecting);
    _socket.abort();
    _socket.connectToHost(_host, _port);
}

void TcpMgr::StopReconnect()
{
    _reconnect_timer.stop();
    _reconnect_attempt = 0;
}

void TcpMgr::SendChatLogin()
{
    if (_server_info.Uid <= 0 || _server_info.Token.isEmpty()) {
        qWarning() << "cannot reconnect without saved UID/token";
        _reconnecting_login = false;
        _can_auto_reconnect = false;
        SetConnectionState(ConnectionState::Disconnected);
        _manual_disconnect = true;
        _socket.abort();
        _manual_disconnect = false;
        return;
    }

    QJsonObject jsonObj;
    jsonObj["uid"] = _server_info.Uid;
    jsonObj["token"] = _server_info.Token;
    const QByteArray payload =
        QJsonDocument(jsonObj).toJson(QJsonDocument::Compact);
    slot_send_data(ReqId::ID_CHAT_LOGIN, payload);
}

void TcpMgr::Shutdown()
{
    _manual_disconnect = true;
    _can_auto_reconnect = false;
    _reconnecting_login = false;
    StopReconnect();
    StopHeartbeat();
    _login_timer.stop();
    SetConnectionState(ConnectionState::Disconnected);
    _socket.abort();
}

void TcpMgr::slot_send_data(ReqId reqId, QByteArray dataBytes)
{
    if (_socket.state() != QAbstractSocket::ConnectedState) {
        qWarning() << "cannot send data while TCP socket is disconnected";
        return;
    }

    if (dataBytes.size() > 2048) {
        qWarning() << "TCP payload exceeds 2048 bytes:" << dataBytes.size();
        return;
    }

    uint16_t id = reqId;
    quint16 len = static_cast<quint16>(dataBytes.size());

    QByteArray block;
    QDataStream out(&block,QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::BigEndian);

    out<<id<<len;
    block.append(dataBytes);

    _socket.write(block);

    // 发的是聊天登录请求，开始等回包
    if(reqId == ReqId::ID_CHAT_LOGIN){
        _login_timer.start();
    }
}

