#include "chatuserwid.h"
#include "ui_chatuserwid.h"
#include "avatarimageutils.h"

ChatUserWid::ChatUserWid(QWidget *parent)
    : ListItemBase(parent)
    , ui(new Ui::ChatUserWid)
{
    ui->setupUi(this);
    SetItemType(ListItemType::CHAT_USER_ITEM);
}

ChatUserWid::~ChatUserWid()
{
    delete ui;
}

void ChatUserWid::SetInfo(std::shared_ptr<UserInfo> user_info)
{
    if (!user_info) {
        qWarning() << "ChatUserWid::SetInfo received null UserInfo";
        return;
    }

    _user_info = user_info;

    // 加载图片
    QPixmap pixmap(_user_info->_icon);

    ui->icon_lb->setScaledContents(false);
    ui->icon_lb->setPixmap(AvatarImageUtils::roundedPixmap(
        pixmap, ui->icon_lb->size(), 10.0, ui->icon_lb->devicePixelRatioF()));

    ui->user_name_lb->setText(_user_info->_name);
    ui->user_chat_lb->setText(_user_info->_last_msg);
}

void ChatUserWid::SetInfo(std::shared_ptr<FriendInfo> friend_info)
{
    if (!friend_info) {
        qWarning() << "ChatUserWid::SetInfo received null FriendInfo";
        return;
    }

    _user_info = std::make_shared<UserInfo>(friend_info);
    // 加载图片
    QPixmap pixmap(_user_info->_icon);

    ui->icon_lb->setScaledContents(false);
    ui->icon_lb->setPixmap(AvatarImageUtils::roundedPixmap(
        pixmap, ui->icon_lb->size(), 10.0, ui->icon_lb->devicePixelRatioF()));

    ui->user_name_lb->setText(_user_info->_name);
    ui->user_chat_lb->setText(_user_info->_last_msg);
}

std::shared_ptr<UserInfo> ChatUserWid::GetUserInfo()
{
    return _user_info;
}

void ChatUserWid::updateLastMsg(std::vector<std::shared_ptr<TextChatData> > msgs)
{
    if (!_user_info) {
        qWarning() << "ChatUserWid::updateLastMsg called without user info";
        return;
    }

    QString last_msg = "";
    for(auto& msg:msgs){
        if (!msg) {
            continue;
        }
        last_msg = msg->_msg_content;
        _user_info->_chat_msgs.push_back(msg);
    }

    _user_info->_last_msg = last_msg;
    ui->user_chat_lb->setText(_user_info->_last_msg);
}

