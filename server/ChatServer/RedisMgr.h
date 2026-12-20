#pragma once

#include "Singleton.h"
#include <memory>
#include <chrono>
#include <sw/redis++/redis++.h>

class RedisMgr : public Singleton<RedisMgr>
{
	friend class Singleton<RedisMgr>;
public:
	~RedisMgr();

	bool Get(const std::string& key, std::string& val);
	bool Set(const std::string& key, const std::string& val);
	bool SetWithExpire(const std::string& key, const std::string& val, std::chrono::seconds ttl);
	bool SetNxWithExpire(const std::string& key, const std::string& val, std::chrono::seconds ttl);
	bool Del(const std::string& key);
	bool ExistsKey(const std::string& key);

	bool LPush(const std::string& key, const std::string& val);
	bool LPop(const std::string& key, std::string& val);
	bool RPush(const std::string& key, const std::string& val);
	bool RPop(const std::string& key, std::string& val);

	bool HSet(const std::string& key, const std::string& hkey, const std::string& value);
	bool HSet(const char* key, const char* hkey, const char* hvalue, std::size_t h_value_len);
	std::string HGet(const std::string& key, const std::string& hkey);
	bool HIncrBy(const std::string& key, const std::string& field, long long increment, long long& value);
	bool HDel(const std::string& key, const std::string& field);

	// 分布式锁
	std::string acquireLock(const std::string& lockName, int lockTimeout, int acquireTimeOut);
	bool releaseLock(const std::string& lockName, const std::string& identifier);
	void IncreaseCount(const std::string& server_name);
	void DecreaseCount(const std::string& server_name);
	void InitCount(const std::string& server_name);
	void DelCount(const std::string& server_name);

	void Close() {
		_redis.reset();
	}

private:
	RedisMgr();
	std::unique_ptr<sw::redis::Redis> _redis;
};
