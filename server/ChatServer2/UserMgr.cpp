#include "UserMgr.h"
#include "CSession.h"
#include "RedisMgr.h"

UserMgr::UserMgr() {

}

UserMgr::~UserMgr() {
	_uid_to_session.clear();
}

std::shared_ptr<CSession> UserMgr::GetSession(int uid)
{
	std::lock_guard<std::mutex> lk(_session_mtx);
	auto iter = _uid_to_session.find(uid);
	if (iter == _uid_to_session.end()) return nullptr;

	return iter->second;
}

void UserMgr::SetUserSession(int uid, std::shared_ptr<CSession> session)
{
	std::lock_guard<std::mutex> lk(_session_mtx);
	_uid_to_session[uid] = session;
}

void UserMgr::RmvUserSession(int uid, const std::string& session_id)
{
	std::lock_guard<std::mutex> lk(_session_mtx);
	auto iter = _uid_to_session.find(uid);
	if (iter == _uid_to_session.end()) {
		return;
	}

	auto recorded_session_id = iter->second->GetSessionId();
	// 不相等说明是其他地方登陆了
	if (session_id != recorded_session_id) return;

	_uid_to_session.erase(iter);
}

