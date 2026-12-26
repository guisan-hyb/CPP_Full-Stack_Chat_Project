#include "findsuccessdlg.h"
#include "applyfriend.h"
#include "avatarimageutils.h"
#include "ui_findsuccessdlg.h"
#include <QDir>

FindSuccessDlg::FindSuccessDlg(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::FindSuccessDlg), _parent(parent)
{
    // 对于查找好友操作，我们以后扩充的时候，
    // 先获取它头像的一个链接，再根据这个链接采用https服务去访问这个资源，并把它下载到static文件夹下
    // 再根据这个文件夹获取到它查找到的图片结果

    ui->setupUi(this);
    // 设置对话框标题
    setWindowTitle("添加");
    // 隐藏对话框标题栏
    setWindowFlags(windowFlags() | Qt::FramelessWindowHint);
    this->setObjectName("FindSuccessDlg");
    // 获取当前应用程序的路径
    QString app_path = QCoreApplication::applicationDirPath();
    QString pix_path = QDir::toNativeSeparators(app_path +
                                                QDir::separator() + "static"+QDir::separator()+"head_1.jpg");
    ui->head_lb->setScaledContents(false);
    ui->head_lb->setPixmap(AvatarImageUtils::circularPixmap(
        QPixmap(pix_path).toImage(), ui->head_lb->size(), ui->head_lb->devicePixelRatioF()));
    ui->add_friend_btn->SetState("normal","hover","press");
    this->setModal(true);
}

FindSuccessDlg::~FindSuccessDlg()
{
    delete ui;
}

void FindSuccessDlg::SetSearchInfo(std::shared_ptr<SearchInfo> si)
{
    ui->name_lb->setText(si->_name);
    ui->head_lb->setPixmap(AvatarImageUtils::circularPixmap(
        QPixmap(si->_icon).toImage(), ui->head_lb->size(), ui->head_lb->devicePixelRatioF()));
    _si = si;
}

void FindSuccessDlg::on_add_friend_btn_clicked()
{
    this->hide();
    // 弹出加好友界面
    auto applyFriend = new ApplyFriend(_parent);
    applyFriend->SetSearchInfo(_si);
    applyFriend->setModal(true);
    applyFriend->show();
}
