#include "CServer.h"
#include <iostream>
#include "CSession.h"
#include "AsioIOServicePool.h"
#include "UserMgr.h"
#include "ConfigMgr.h"
#include "RedisMgr.h"

CServer::CServer(net::io_context& ioc, short port_num)
	: _acceptor(ioc, { net::ip::tcp::v4(),static_cast<net::ip::port_type>(port_num) }),
	_port(port_num), _timer(ioc, std::chrono::seconds(45))
{
	std::cout << "Server start success, on port: " << port_num << std::endl;
	_timer.async_wait([this](const boost::system::error_code& e) {
		on_timer(e);
	});
	StartAccept();
}

CServer::~CServer()
{
	std::cout << "Server destruct listen on port : " << _port << std::endl;
}

void CServer::ClearSession(const std::string& session_id)
{
	std::shared_ptr<CSession> tmp_sess;
	{
		std::lock_guard<std::mutex> lk(_mtx);

		auto it = _sessions.find(session_id);
		if (it == _sessions.end()) return;

		tmp_sess = it->second;
		_sessions.erase(it);
	}

	int uid = tmp_sess->GetUserId();

	// 未登录连接直接返回
	if (uid <= 0) return;// 0 只存在于"连接已建立、但登录还没成功"这段区间里

	UserMgr::GetInst()->RmvUserSession(uid, session_id);

	std::string server_name = ConfigMgr::GetInst()["SelfServer"]["Name"];
	RedisMgr::GetInst()->DecreaseCount(server_name);
}

void CServer::on_timer(const boost::system::error_code& e)
{
	std::vector<std::shared_ptr<CSession>> expired_sessions;

	{
		std::lock_guard<std::mutex> lk(_mtx);
		time_t now = std::time(nullptr);
		for (auto iter = _sessions.begin(); iter != _sessions.end(); ++iter) {
			if (iter->second->IsHeartbeatExpired(now)) {
				// Close 会让异步读操作失败，读错误回调随后负责 ClearSession 和扣减在线人数
				iter->second->Close();
				expired_sessions.push_back(iter->second);
			}
		}
	}

	// 不在持有会话注册表锁时等待 Redis
	for (auto& session : expired_sessions) {
		session->DealExceptionSession();
	}

	_timer.expires_after(std::chrono::seconds(45));
	_timer.async_wait([this](boost::system::error_code ec) {
		on_timer(ec);
	});
}

void CServer::StartAccept()
{
	auto& io_service = AsioIOServicePool::GetInst()->GetIOService();
	auto new_session = std::make_shared<CSession>(io_service, this);
	_acceptor.async_accept(new_session->GetSocket(), [this, new_session](boost::system::error_code ec) {
		if (!ec) {
			new_session->Start();
			std::lock_guard<std::mutex> lk(_mtx);
			_sessions[new_session->GetSessionId()] = new_session;
		}
		else {
			std::cerr<< "session accept failed, error is " << ec.what() << std::endl;
		}

		StartAccept();
	});
}

