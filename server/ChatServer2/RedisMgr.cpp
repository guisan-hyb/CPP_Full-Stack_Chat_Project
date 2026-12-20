#include "RedisMgr.h"
#include "ConfigMgr.h"
#include "const.h"

#include <iostream>
#include <chrono>
#include <boost/uuid/uuid_io.hpp>
#include <boost/uuid/uuid_generators.hpp>

RedisMgr::RedisMgr() {
	auto& cfg = ConfigMgr::GetInst();
	auto& host = cfg["Redis"]["Host"];
	auto& port = cfg["Redis"]["Port"];
	auto& pwd = cfg["Redis"]["Passwd"];

	try {
		sw::redis::ConnectionOptions conn_opts;
		conn_opts.host = host;
		conn_opts.port = std::stoi(port);
		if (!pwd.empty()) {
			conn_opts.password = pwd;
		}

		conn_opts.connect_timeout = std::chrono::milliseconds(100);
		conn_opts.socket_timeout = std::chrono::milliseconds(100);

		sw::redis::ConnectionPoolOptions pool_opts;
		pool_opts.size = 5;
		pool_opts.wait_timeout = std::chrono::milliseconds(100);
		pool_opts.connection_lifetime = std::chrono::minutes(5);

		_redis = std::make_unique<sw::redis::Redis>(conn_opts, pool_opts);
		std::cout << "Redis connect success" << std::endl;
	}
	catch (const std::exception& e) {
		std::cerr << "Redis connect failed: " << e.what() << std::endl;
	}
}

RedisMgr::~RedisMgr() {

}



bool RedisMgr::Get(const std::string& key, std::string& val) {
	try {
		if (!_redis) {
			std::cerr << "Redis client is not initialized" << std::endl;
			return false;
		}

		auto res_val = _redis->get(key);
		if (res_val) {
			val = *res_val;
			return true;
		}
		
		return false;
	}
	catch (const std::exception& e) {
		std::cerr << "GET error: " << e.what() << std::endl;
		return false;
	}
}

bool RedisMgr::Set(const std::string& key, const std::string& value)
{
	try {
		_redis->set(key, value);
		return true;
	}
	catch (const std::exception& e) {
		std::cerr << "SET error: " << e.what() << std::endl;
		return false;
	}
}

bool RedisMgr::SetWithExpire(const std::string& key, const std::string& value, std::chrono::seconds ttl)
{
	try {
		if (ttl.count() <= 0) {
			return false;
		}
		_redis->set(key, value, ttl);
		return true;
	}
	catch (const std::exception& e) {
		std::cerr << "SETEX error: " << e.what() << std::endl;
		return false;
	}
}

bool RedisMgr::SetNxWithExpire(const std::string& key, const std::string& val, std::chrono::seconds ttl)
{
	try {
		if (ttl.count() <= 0) return false;

		return _redis->set(key, val, ttl, sw::redis::UpdateType::NOT_EXIST);
	}
	catch (const std::exception& e) {
		std::cerr << "SET NX error: " << e.what() << std::endl;
		return false;
	}
}



bool RedisMgr::Del(const std::string& key)
{
	try {
		_redis->del(key);
		return true;
	}
	catch (const std::exception& e) {
		std::cerr << "DEL error: " << e.what() << std::endl;
		return false;
	}
}

bool RedisMgr::ExistsKey(const std::string& key)
{
	try {
		return _redis->exists(key) > 0;
	}
	catch (const std::exception& e) {
		std::cerr << "EXISTS error: " << e.what() << std::endl;
		return false;
	}
}




bool RedisMgr::LPush(const std::string& key, const std::string& value)
{
	try {
		_redis->lpush(key, value);
		return true;
	}
	catch (const std::exception&) {
		return false;
	}
}

bool RedisMgr::LPop(const std::string& key, std::string& value)
{
	try {
		auto val = _redis->lpop(key);
		if (val) {
			value = *val;
			return true;
		}
		return false;
	}
	catch (const std::exception&) {
		return false;
	}
}

bool RedisMgr::RPush(const std::string& key, const std::string& value)
{
	try {
		_redis->rpush(key, value);
		return true;
	}
	catch (const std::exception&) {
		return false;
	}
}

bool RedisMgr::RPop(const std::string& key, std::string& value)
{
	try {
		auto val = _redis->rpop(key);
		if (val) {
			value = *val;
			return true;
		}
		return false;
	}
	catch (const std::exception&) {
		return false;
	}
}






bool RedisMgr::HSet(const std::string& key, const std::string& hkey, const std::string& value)
{
	try {
		_redis->hset(key, hkey, value);
		return true;
	}
	catch (const std::exception&) {
		return false;
	}
}

// 支持 char* 和长度，用于存二进制数据
bool RedisMgr::HSet(const char* key, const char* hkey, const char* hvalue, size_t hvaluelen)
{
	try {
		_redis->hset(std::string(key), std::string(hkey),
			std::string(hvalue, hvaluelen));
		return true;
	}
	catch (const std::exception&) {
		return false;
	}
}

std::string RedisMgr::HGet(const std::string& key, const std::string& hkey)
{
	try {
		auto val = _redis->hget(key, hkey);
		if (val) {
			return *val;
		}
		return "";
	}
	catch (const std::exception&) {
		return "";
	}
}

bool RedisMgr::HIncrBy(const std::string& key, const std::string& field, long long increment, long long& value)
{
	try {
		value = _redis->hincrby(key, field, increment);
		return true;
	}
	catch (const std::exception& e) {
		std::cerr << "HINCRBY error: " << e.what() << std::endl;
		return false;
	}
}

bool RedisMgr::HDel(const std::string& key, const std::string& field)
{
	try {
		_redis->hdel(key, field);
		return true;
	}
	catch (const std::exception&) {
		return false;
	}
}


std::string RedisMgr::acquireLock(const std::string& lockName, int lockTimeout, int acquireTimeOut)
{
	boost::uuids::uuid a_uuid = boost::uuids::random_generator()();
	std::string identifier = boost::uuids::to_string(a_uuid);

	std::string lockKey = std::string(LOCK_PREFIX) + lockName;
	std::chrono::steady_clock::time_point deadline = std::chrono::steady_clock::now() + std::chrono::seconds(acquireTimeOut);

	while (true) {
		if (SetNxWithExpire(lockKey,identifier,std::chrono::seconds(lockTimeout))) {
			return identifier;
		}

		if (std::chrono::steady_clock::now() >= deadline) {
			return "";
		}

		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	}
}

bool RedisMgr::releaseLock(const std::string& lockName, const std::string& identifier)
{
	std::string lockKey = std::string(LOCK_PREFIX) + lockName;

	static constexpr const char* lua_script = R"lua(
	if redis.call('get', KEYS[1]) == ARGV[1] then
		return redis.call('del', KEYS[1])
	else
		return 0
	end
	)lua";

	try {
		long long removed = _redis->eval<long long>(lua_script, { lockKey }, { identifier });
		return removed == 1;
	}
	catch (const std::exception& e) {
		std::cerr << "EVAL error: " << e.what() << std::endl;
		return false;
	}
}

void RedisMgr::IncreaseCount(const std::string& server_name)
{
	long long count = 0;
	if (!RedisMgr::GetInst()->HIncrBy(std::string(LOGIN_COUNT), server_name, 1, count)) {
		std::cerr << "failed to increase login count for " << server_name << std::endl;
	}
}

void RedisMgr::DecreaseCount(const std::string& server_name)
{
	long long count = 0;
	if (!RedisMgr::GetInst()->HIncrBy(std::string(LOGIN_COUNT), server_name, -1, count)) {
		std::cerr << "failed to decrease login count for " << server_name << std::endl;
	}
	else if (count < 0) {
		std::cerr << "login count became negative for " << server_name << ": " << count << std::endl;
	}
}

void RedisMgr::InitCount(const std::string& server_name)
{
	RedisMgr::GetInst()->HSet(std::string(LOGIN_COUNT), server_name, "0");
}

void RedisMgr::DelCount(const std::string& server_name)
{
	RedisMgr::GetInst()->HDel(std::string(LOGIN_COUNT), server_name);
}


/*
void RedisMgr::IncreaseCount(const std::string& server_name)
{
	auto lock_key = std::string(LOCK_COUNT);
	auto identifier = RedisMgr::GetInst()->acquireLock(lock_key, LOCK_TIME_OUT, ACQUIRE_TIME_OUT);
	Defer redis_lock_guard([this, lock_key, identifier]() {
		RedisMgr::GetInst()->releaseLock(lock_key, identifier);
	});

	// 将登陆数量增加
	auto rd_res = RedisMgr::GetInst()->HGet(std::string(LOGIN_COUNT), server_name);
	int count = 0;
	if (!rd_res.empty()) {
		count = std::stoi(rd_res);
	}

	count++;
	auto count_str = std::to_string(count);
	RedisMgr::GetInst()->HSet(std::string(LOGIN_COUNT), server_name, count_str);
}

void RedisMgr::DecreaseCount(const std::string& server_name)
{
	auto lock_key = std::string(LOCK_COUNT);
	auto identifier = RedisMgr::GetInst()->acquireLock(lock_key, LOCK_TIME_OUT, ACQUIRE_TIME_OUT);
	Defer redis_lock_guard([this, lock_key, identifier]() {
		RedisMgr::GetInst()->releaseLock(lock_key, identifier);
		});

	// 将登陆数量减少
	auto rd_res = RedisMgr::GetInst()->HGet(std::string(LOGIN_COUNT), server_name);
	int count = 0;
	if (!rd_res.empty()) {
		count = std::stoi(rd_res);
		if (count > 0) count--;
	}

	auto count_str = std::to_string(count);
	RedisMgr::GetInst()->HSet(std::string(LOGIN_COUNT), server_name, count_str);
}

void RedisMgr::InitCount(const std::string& server_name)
{
	auto lock_key = std::string(LOCK_COUNT);
	auto identifier = RedisMgr::GetInst()->acquireLock(lock_key, LOCK_TIME_OUT, ACQUIRE_TIME_OUT);
	Defer redis_lock_guard([this, lock_key, identifier]() {
		RedisMgr::GetInst()->releaseLock(lock_key, identifier);
	});

	RedisMgr::GetInst()->HSet(std::string(LOGIN_COUNT), server_name, "0");
}

void RedisMgr::DelCount(const std::string& server_name)
{
	auto lock_key = std::string(LOCK_COUNT);
	auto identifier = RedisMgr::GetInst()->acquireLock(lock_key, LOCK_TIME_OUT, ACQUIRE_TIME_OUT);
	Defer redis_lock_guard([this, lock_key, identifier]() {
		RedisMgr::GetInst()->releaseLock(lock_key, identifier);
		});

	RedisMgr::GetInst()->HDel(std::string(LOGIN_COUNT), server_name);
}

*/
