#pragma once

#include <boost/asio.hpp>
#include <memory>
#include <queue>
#include <mutex>
#include "MsgNode.h"

namespace net = boost::asio;

class CServer;

class CSession : public std::enable_shared_from_this<CSession>
{
public:
	CSession(net::io_context& ioc, CServer* server);
	~CSession();
	net::ip::tcp::socket& GetSocket();
	const std::string& GetSessionId();
	void SetUserId(int uid);
	int GetUserId();

	void Start();
	void Send(std::string& msg, short msg_id);
	void Close();

	void NotifyOffline(int uid);
	bool IsHeartbeatExpired(std::time_t& now);
	void UpdateHeartbeat();
	void DealExceptionSession();
	std::mutex& GetLifeCycleMtx();
	bool IsClosingUnderSameLock();

private:
	void DoWrite();
	void HandleReadHead(boost::system::error_code, std::size_t bytes_transferred, std::shared_ptr<CSession> _self_shared);
	void HandleReadMsg(boost::system::error_code, std::size_t bytes_transferred, std::shared_ptr<CSession> _self_shared);
	void ArmCloseDeadline();

private:
	net::ip::tcp::socket _socket;
	CServer* _server;
	std::string _session_id;
	std::atomic<int> _user_id;

	// 心跳
	std::atomic<time_t> _last_heartbeat; // 记录上次接受数据的时间
	std::mutex _lifecycle_mtx; // 生命周期门锁 -> 登录提交与关闭决策锁 -> 同一个新会话正在完成登录时又被心跳线程关闭

	std::shared_ptr<RecvNode> _recv_head_node;
	std::shared_ptr<RecvNode> _recv_msg_node;
	std::queue<std::shared_ptr<SendNode>> _send_que;
	std::mutex _send_mtx;

	std::atomic<bool> _b_stop; // 会话正在关闭
	std::atomic<bool> _close_after_write; // 明确的关闭意图 -> 发送队列排空后关闭
	net::steady_timer _close_deadline;
};




class LogicNode {
	friend class LogicSystem;
public:
	LogicNode(std::shared_ptr<CSession> session, std::shared_ptr<RecvNode> recvnode)
		: _session(session), _recvnode(recvnode)
	{ }

private:
	std::shared_ptr<CSession> _session;
	std::shared_ptr<RecvNode> _recvnode;
};
