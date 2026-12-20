#include "CSession.h"
#include "CServer.h"
#include <boost/uuid/uuid_io.hpp>
#include <boost/uuid/uuid_generators.hpp>
#include "const.h"
#include <iostream>
#include "LogicSystem.h"
#include "RedisMgr.h"

CSession::CSession(net::io_context& ioc, CServer* server)
	: _socket(ioc), _server(server), _b_stop(false), _user_id(0), _close_deadline(ioc), _close_after_write(false)
{
	boost::uuids::uuid a_uuid = boost::uuids::random_generator()();
	_session_id = boost::uuids::to_string(a_uuid);

	_recv_head_node = std::make_shared<RecvNode>(HEAD_TOTAL_LEN, 0);
}

CSession::~CSession()
{
	Close();
}

net::ip::tcp::socket& CSession::GetSocket() {
	return _socket;
}

const std::string& CSession::GetSessionId()
{
	return _session_id;
}

void CSession::SetUserId(int uid)
{
	_user_id = uid;
}

int CSession::GetUserId()
{
	return _user_id;
}

void CSession::Start() {
	_recv_head_node->Clear();
	net::async_read(_socket, net::buffer(_recv_head_node->_data, HEAD_TOTAL_LEN),
		std::bind(&CSession::HandleReadHead, this, std::placeholders::_1, std::placeholders::_2,
			shared_from_this()));
}

void CSession::Send(std::string& msg, short msg_id)
{
	std::lock_guard<std::mutex> lk(_send_mtx);
	if (_b_stop.load()) return; // 对话正在关闭，不接收新的消息

	int send_que_size = _send_que.size();
	if (send_que_size > MAX_SENDQUE) {
		std::cout << "session: " << _session_id << " send que failed, size is: " << MAX_SENDQUE << std::endl;
		return;
	}

	_send_que.push(std::make_shared<SendNode>(msg.data(), msg.size(), msg_id));

	if (send_que_size > 0) return;

	DoWrite();
}

void CSession::Close() {
	_b_stop = true;
	_socket.close();
}

void CSession::NotifyOffline(int uid)
{
	json rtvalue;
	rtvalue["error"] = ErrorCodes::Success;
	rtvalue["uid"] = uid;

	std::string return_str = rtvalue.dump();

	std::lock_guard<std::mutex> lk(_send_mtx);

	if (_b_stop.load()) return;

	// 关闭意图：阻止新的 Send 入队，也阻止继续处理该连接的新请求
	_b_stop.store(true);
	_close_after_write.store(true);

	const bool was_empty = _send_que.empty();
	_send_que.push(std::make_shared<SendNode>(return_str.data(), return_str.size(), ID_NOTIFY_OFF_LINE_REQ));

	// 如果原来没有发送任务，启动写队列；否则当前 DoWrite 链会继续处理到这一条
	if (was_empty) {
		DoWrite();
	}

	// 启动超时定时器
	net::post(_socket.get_executor(), [this]() {
		this->ArmCloseDeadline();
	});

	return;
}

void CSession::DoWrite()
{
	try
	{
		auto self = shared_from_this();
		auto& msgnode = _send_que.front();

		net::async_write(_socket, net::buffer(msgnode->_data, msgnode->_total_len),
			[self, this](boost::system::error_code ec, std::size_t) {
				try
				{
					if (!ec) {
						bool should_close = false;

						{
							std::lock_guard<std::mutex> lk(_send_mtx);
							_send_que.pop();

							if (!_send_que.empty()) {
								DoWrite();
							}
							else if (_close_after_write) {
								should_close = true;
							}
						}

						// 不要持有 _send_mtx 关闭和清理
						if (should_close) {
							_close_deadline.cancel();
							Close();
							_server->ClearSession(_session_id);
						}
					}
					else {
						std::cout << "handle write failed, error code is: " << ec.message() << std::endl;

						// 处理 session
						Close();
						_server->ClearSession(_session_id);

						auto uid_str = std::to_string(_user_id);
						auto identifier = RedisMgr::GetInst()->acquireLock(uid_str, LOCK_TIME_OUT, ACQUIRE_TIME_OUT);
						if (identifier.empty()) return;

						Defer redis_lock_guard([this, self, uid_str, identifier]() {
							RedisMgr::GetInst()->releaseLock(uid_str, identifier);
							});

						std::string redis_session_id = "";
						std::string uid_session_key = std::string(USER_SESSION_PREFIX) + std::string(uid_str);
						bool success = RedisMgr::GetInst()->Get(uid_session_key, redis_session_id);
						if (!success) return;

						// 当前账户已经重新登陆，直接return
						if (redis_session_id != _session_id) return;

						RedisMgr::GetInst()->Del(std::string(USER_SESSION_PREFIX) + uid_str);
						RedisMgr::GetInst()->Del(std::string(USERIPPREFIX) + uid_str);
					}
				}
				catch (const std::exception& e)
				{
					std::cerr << "Exception code: " << e.what() << std::endl;
				}
			});
	}
	catch (const std::exception& e)
	{
		std::cerr << "Exception code is: " << e.what() << std::endl;
	}
}

void CSession::HandleReadHead(boost::system::error_code ec, std::size_t bytes_transferred, std::shared_ptr<CSession> _self_shared)
{
	try
	{
		if (!ec) {
			if (_b_stop.load()) return; // 会话正在关闭，不接收新的消息

			if (bytes_transferred < HEAD_TOTAL_LEN) {
				Close();
				_server->ClearSession(_session_id);
				std::cerr << "read head lenth error" << std::endl;
				return;
			}

			short msg_id = 0;
			memcpy(&msg_id, _recv_head_node->_data, HEAD_ID_LEN);
			msg_id = net::detail::socket_ops::network_to_host_short(msg_id);
			if (msg_id > MAX_LENGTH) {
				std::cout << "invalid msg_id is: " << msg_id << std::endl;
				Close();
				_server->ClearSession(_session_id);
				return;
			}

			short msg_len = 0;
			memcpy(&msg_len, _recv_head_node->_data + HEAD_ID_LEN, HEAD_DATA_LEN);
			msg_len = net::detail::socket_ops::network_to_host_short(msg_len);
			if (msg_len > MAX_LENGTH) {
				std::cout << "invalid msg_len is: " << msg_len << std::endl;
				Close();
				_server->ClearSession(_session_id);
				return;
			}

			_recv_msg_node = std::make_shared<RecvNode>(msg_len, msg_id);
			net::async_read(_socket, net::buffer(_recv_msg_node->_data, _recv_msg_node->_total_len),
				std::bind(&CSession::HandleReadMsg, this, std::placeholders::_1, std::placeholders::_2,
					shared_from_this()));
		}
		else {
			std::cerr << "handle read head failed, error: " << ec.message() << std::endl;
			// 处理 session
			Close();
			_server->ClearSession(_session_id);

			auto uid_str = std::to_string(_user_id);
			auto identifier = RedisMgr::GetInst()->acquireLock(uid_str, LOCK_TIME_OUT, ACQUIRE_TIME_OUT);
			if (identifier.empty()) return;

			Defer redis_lock_guard([this, _self_shared, uid_str, identifier]() {
				RedisMgr::GetInst()->releaseLock(uid_str, identifier);
				});

			std::string redis_session_id = "";
			std::string uid_session_key = std::string(USER_SESSION_PREFIX) + std::string(uid_str);
			bool success = RedisMgr::GetInst()->Get(uid_session_key, redis_session_id);
			if (!success) return;

			// 当前账户已经重新登陆，直接return
			if (redis_session_id != _session_id) return;

			RedisMgr::GetInst()->Del(std::string(USER_SESSION_PREFIX) + uid_str);
			RedisMgr::GetInst()->Del(std::string(USERIPPREFIX) + uid_str);
		}
	}
	catch (const std::exception& e)
	{
		std::cerr << "Exception code: " << e.what() << std::endl;
	}
}

void CSession::HandleReadMsg(boost::system::error_code ec, std::size_t bytes_transferred, std::shared_ptr<CSession> _self_shared)
{
	try
	{
		if (!ec) {
			if (_b_stop.load()) return; // 会话正在关闭，不接受新的消息

			if (bytes_transferred < _recv_msg_node->_total_len) {
				Close();
				_server->ClearSession(_session_id);
				std::cerr << "read msg lenth error" << std::endl;
				return;
			}

			_recv_msg_node->_data[_recv_msg_node->_total_len] = '\0';

			// 投递到逻辑队列
			LogicSystem::GetInst()->PostMsgToQue(std::make_shared<LogicNode>(_self_shared, _recv_msg_node));

			_recv_head_node->Clear();
			net::async_read(_socket, net::buffer(_recv_head_node->_data, _recv_head_node->_total_len),
				std::bind(&CSession::HandleReadHead, this, std::placeholders::_1, std::placeholders::_2,
					shared_from_this()));
		}
		else {
			std::cerr << "handle read head failed, error: " << ec.message() << std::endl;

			// 处理 session
			Close();
			_server->ClearSession(_session_id);

			auto uid_str = std::to_string(_user_id);
			auto identifier = RedisMgr::GetInst()->acquireLock(uid_str, LOCK_TIME_OUT, ACQUIRE_TIME_OUT);
			if (identifier.empty()) return;

			Defer redis_lock_guard([this, _self_shared, uid_str, identifier]() {
				RedisMgr::GetInst()->releaseLock(uid_str, identifier);
				});

			std::string redis_session_id = "";
			std::string uid_session_key = std::string(USER_SESSION_PREFIX) + std::string(uid_str);
			bool success = RedisMgr::GetInst()->Get(uid_session_key, redis_session_id);
			if (!success) return;

			// 当前账户已经重新登陆，直接return
			if (redis_session_id != _session_id) return;

			RedisMgr::GetInst()->Del(std::string(USER_SESSION_PREFIX) + uid_str);
			RedisMgr::GetInst()->Del(std::string(USERIPPREFIX) + uid_str);
		}
	}
	catch (const std::exception& e)
	{
		std::cerr << "Exception code: " << e.what() << std::endl;
	}
}

void CSession::ArmCloseDeadline()
{
	auto self = shared_from_this();
	_close_deadline.expires_after(std::chrono::seconds(2));
	_close_deadline.async_wait([this, self](const boost::system::error_code& ec) {
		if (ec) {
			return;
		}

		// 下线通知迟迟写不出去，强制关闭
		this->Close();
		_server->ClearSession(_session_id);
	});
}

