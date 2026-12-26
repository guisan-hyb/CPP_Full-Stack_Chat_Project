#include "applyfrienditem.h"
#include "ui_applyfrienditem.h"
#include "avatarimageutils.h"

ApplyFriendItem::ApplyFriendItem(QWidget *parent) :
    ListItemBase(parent), _added(false),
    ui(new Ui::ApplyFriendItem)
{
    ui->setupUi(this);
    SetItemType(ListItemType::APPLY_FRIEND_ITEM);
    ui->addBtn->SetState("normal","hover", "press");
    ui->addBtn->hide();
    connect(ui->addBtn, &ClickedBtn::clicked,  [this](){
        emit this->sig_auth_friend(_apply_info);
    });
}

ApplyFriendItem::~ApplyFriendItem()
{
    delete ui;
}

void ApplyFriendItem::SetInfo(std::shared_ptr<ApplyInfo> apply_info)
{
    _apply_info = apply_info;
    // 加载图片
    QPixmap pixmap(_apply_info->_icon);

    ui->icon_lb->setScaledContents(false);
    ui->icon_lb->setPixmap(AvatarImageUtils::roundedPixmap(
        pixmap, ui->icon_lb->size(), 10.0, ui->icon_lb->devicePixelRatioF()));

    ui->user_chat_lb->setText(_apply_info->_desc);
    ui->user_name_lb->setText(_apply_info->_name);
}

void ApplyFriendItem::ShowAddBtn(bool bshow)
{
    if (bshow) {
        ui->addBtn->show();
        ui->already_add_lb->hide();
        _added = false;
    }
    else {
        ui->addBtn->hide();
        ui->already_add_lb->show();
        _added = true;
    }
}

void ApplyFriendItem::MarkAsAdded()
{
    _apply_info->_status = 1;
    ShowAddBtn(false);
}

int ApplyFriendItem::GetUid() {
    return _apply_info->_uid;
}

