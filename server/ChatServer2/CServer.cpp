#include "CServer.h"
#include <iostream>
#include "CSession.h"
#include "AsioIOServicePool.h"
#include "UserMgr.h"
#include "ConfigMgr.h"
#include "RedisMgr.h"

CServer::CServer(net::io_context& ioc, short port_num)
	: _acceptor(ioc, { net::ip::tcp::v4(),static_cast<net::ip::port_type>(port_num) }), _port(port_num)
{
	std::cout << "Server start success, on port: " << port_num << std::endl;
	StartAccept();
}

CServer::~CServer()
{
	std::cout << "Server destruct listen on port : " << _port << std::endl;
}

void CServer::ClearSession(const std::string& session_id)
{
	std::lock_guard<std::mutex> lk(_mtx);

	auto it = _sessions.find(session_id);
	if (it == _sessions.end()) return;

	int uid = it->second->GetUserId();
	_sessions.erase(it);

	// 未登录连接直接返回
	if (uid <= 0) return;// 0 只存在于"连接已建立、但登录还没成功"这段区间里

	UserMgr::GetInst()->RmvUserSession(uid, session_id);

	long long conn_count = 0;
	std::string server_name = ConfigMgr::GetInst()["SelfServer"]["Name"];
	if (!RedisMgr::GetInst()->HIncrBy(std::string(LOGIN_COUNT), server_name, -1, conn_count)) {
		std::cerr << "failed to decrement login count for " << server_name << std::endl;
	}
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

