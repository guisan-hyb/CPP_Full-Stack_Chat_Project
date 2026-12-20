#pragma once

#include <boost/beast/http.hpp>
#include <boost/beast.hpp>
#include <boost/asio.hpp>
#include <memory>
#include <iostream>
#include "Singleton.h"
#include <functional>
#include <unordered_map>
#include <string>
#include <nlohmann/json.hpp>
#include <filesystem>
#include <fstream>
#include <vector>
#include <thread>
#include <atomic>
#include <queue>
#include <mutex>
#include <condition_variable>
#include <sw/redis++/redis++.h>
#include <chrono>
#include <mysqlx/xdevapi.h>

namespace beast = boost::beast;
namespace http = beast::http;
namespace net = boost::asio;
using tcp = net::ip::tcp;
using json = nlohmann::json;


enum ErrorCodes {
	Success = 0,
	Error_Json = 1001, // json解析错误
	RPC_Failed = 1002, // RPC请求错误
	Verify_Expired = 1003, // 验证码过期
	Verify_Code_Error = 1004, // 验证码错误
	User_Exist = 1005, // 用户已经存在
	Passwd_Error = 1006, // 密码错误
	Email_Not_Match = 1007, // 邮箱不匹配
	Passwd_Up_Failed = 1008, // 更新密码失败
	Passwd_Invalid = 1009, // 密码无效
	Token_Invalid = 1010, // Token无效
	Uid_Invalid = 1011, // uid无效
	CREATE_CHAT_FAILED = 1012, //创建聊天失败
	LOAD_CHAT_FAILED = 1013, //加载聊天失败
	Database_Failed = 1014, //数据库操作失败
	Friend_Required = 1015, //发送双方不是好友
};



class Defer {
public:
	Defer(std::function<void()> f) : _func(f) {}
	~Defer() {
		_func();
	}

private:
	std::function<void()> _func;
};


#define MAX_LENGTH  1024*2
//头部总长度
#define HEAD_TOTAL_LEN 4
//头部id长度
#define HEAD_ID_LEN 2
//头部数据长度
#define HEAD_DATA_LEN 2
#define MAX_RECVQUE  10000
#define MAX_SENDQUE 1000


enum MSG_IDS {
	MSG_CHAT_LOGIN = 1005, //用户登陆
	MSG_CHAT_LOGIN_RSP = 1006, //用户登陆回包
	ID_SEARCH_USER_REQ = 1007, //用户搜索请求
	ID_SEARCH_USER_RSP = 1008, //搜索用户回包
	ID_ADD_FRIEND_REQ = 1009, //申请添加好友请求
	ID_ADD_FRIEND_RSP = 1010, //申请添加好友回复
	ID_NOTIFY_ADD_FRIEND_REQ = 1011,  //通知用户添加好友申请
	ID_AUTH_FRIEND_REQ = 1013,  //认证好友请求
	ID_AUTH_FRIEND_RSP = 1014,  //认证好友回复
	ID_NOTIFY_AUTH_FRIEND_REQ = 1015, //通知用户认证好友申请
	ID_TEXT_CHAT_MSG_REQ = 1017, //文本聊天信息请求
	ID_TEXT_CHAT_MSG_RSP = 1018, //文本聊天信息回复
	ID_NOTIFY_TEXT_CHAT_MSG_REQ = 1019, //通知用户文本聊天信息
	ID_NOTIFY_OFF_LINE_REQ = 1021, //通知用户下线
	ID_HEART_BEAT_REQ = 1023,      //心跳请求
	ID_HEARTBEAT_RSP = 1024,       //心跳回复
	ID_LOAD_CHAT_THREAD_REQ = 1025, //加载聊天线程请求
	ID_LOAD_CHAT_THREAD_RSP = 1026, //加载聊天线程回复
	ID_CREATE_PRIVATE_CHAT_REQ = 1027, //创建私聊请求
	ID_CREATE_PRIVATE_CHAT_RSP = 1028, //创建私聊回复

	ID_LOAD_CHAT_MSG_REQ = 1029,      //加载聊天消息
	ID_LOAD_CHAT_MSG_RSP = 1030,      //加载聊天消息
};

#define USERIPPREFIX  "uip_"
#define USERTOKENPREFIX  "utoken_"
#define IPCOUNTPREFIX  "ipcount_"
#define USER_BASE_INFO "ubaseinfo_"
#define LOGIN_COUNT  "logincount"
#define NAME_INFO  "nameinfo_"
#define LOCK_PREFIX "lock_"
#define USER_SESSION_PREFIX "usession_"
#define LOCK_COUNT "lockcount"

//分布式锁的持有时间
#define LOCK_TIME_OUT 10
//分布式锁的重试时间
#define ACQUIRE_TIME_OUT 5


