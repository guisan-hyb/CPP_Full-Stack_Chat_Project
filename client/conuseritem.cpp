#include "conuseritem.h"
#include "ui_conuseritem.h"
#include "avatarimageutils.h"

ConUserItem::ConUserItem(QWidget *parent) :
    ListItemBase(parent),
    ui(new Ui::ConUserItem)
{
    ui->setupUi(this);
    SetItemType(ListItemType::CONTACT_USER_ITEM);
    ui->red_point->raise();
    ShowRedPoint(false);
}

ConUserItem::~ConUserItem()
{
    delete ui;
}

QSize ConUserItem::sizeHint() const
{
    return QSize(300, 76); // 返回自定义的尺寸
}

void ConUserItem::SetInfo(std::shared_ptr<AuthInfo> auth_info)
{
    _info = std::make_shared<UserInfo>(auth_info);
    // 加载图片
    QPixmap pixmap(_info->_icon);

    ui->icon_lb->setScaledContents(false);
    ui->icon_lb->setPixmap(AvatarImageUtils::roundedPixmap(
        pixmap, ui->icon_lb->size(), 10.0, ui->icon_lb->devicePixelRatioF()));

    ui->user_name_lb->setText(_info->_name);
}

void ConUserItem::SetInfo(int uid, QString name, QString icon)
{
    _info = std::make_shared<UserInfo>(uid,name, name, icon, 0);

    // 加载图片
    QPixmap pixmap(_info->_icon);

    ui->icon_lb->setScaledContents(false);
    ui->icon_lb->setPixmap(AvatarImageUtils::roundedPixmap(
        pixmap, ui->icon_lb->size(), 10.0, ui->icon_lb->devicePixelRatioF()));

    ui->user_name_lb->setText(_info->_name);
}

void ConUserItem::SetInfo(std::shared_ptr<AuthRsp> auth_rsp){
    _info = std::make_shared<UserInfo>(auth_rsp);

    // 加载图片
    QPixmap pixmap(_info->_icon);

    ui->icon_lb->setScaledContents(false);
    ui->icon_lb->setPixmap(AvatarImageUtils::roundedPixmap(
        pixmap, ui->icon_lb->size(), 10.0, ui->icon_lb->devicePixelRatioF()));

    ui->user_name_lb->setText(_info->_name);
}

void ConUserItem::ShowRedPoint(bool show)
{
    if(show){
        ui->red_point->show();
    }else{
        ui->red_point->hide();
    }

}

std::shared_ptr<UserInfo> ConUserItem::GetInfo()
{
    return _info;
}

