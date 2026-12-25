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
	// _timer.async_wait(std::bind(&CServer::on_timer, this, std::placeholders::_1));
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
	std::vector<std::shared_ptr<CSession>> _expired_sessions;
	
	// 加锁遍历session
	{
		std::lock_guard<std::mutex> lk(_mtx);
		time_t now = std::time(nullptr);
		for (auto iter = _sessions.begin(); iter != _sessions.end(); ++iter) {
			auto b_expired = iter->second->IsHeartbeatExpired(now);
			if (b_expired) {
				// 关闭socket, 其实这里也会触发async_read的错误处理
				iter->second->Close();
				// 收集过期信息
				_expired_sessions.push_back(iter->second);
			}
		}
	}

	// // 设置session数量
	//auto self_name = ConfigMgr::GetInst()["SelfServer"]["Name"];
	//auto count_str = std::to_string(session_count);
	//RedisMgr::GetInst()->HSet(std::string(LOGIN_COUNT), self_name, count_str);
	//
	/*这里不能这么写，会二次扣减登陆人数的记录*/
	/*
		因为 CSession Close之后，会让异步读操作失败，再由读错误回调稍后调用 ClearSession
		这是一种间接依赖
	*/


	// 处理过期CSession, 单独提出，避免死锁
	for (auto& session : _expired_sessions) {
		session->DealExceptionSession();
	}

	// 再次设置下一个60s检测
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

