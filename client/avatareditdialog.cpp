#include "avatareditdialog.h"
#include "avatarimageeditor.h"
#include "avatarimageutils.h"
#include "avatarstore.h"

#include <QApplication>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMimeData>
#include <QPushButton>
#include <QStandardPaths>
#include <QUrl>
#include <QVBoxLayout>

namespace {

QLabel *makeTextLabel(const QString &text, const QString &objectName, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setObjectName(objectName);
    label->setWordWrap(true);
    return label;
}

} // namespace

AvatarEditDialog::AvatarEditDialog(const QImage &initialImage, QWidget *parent)
    : QDialog(parent)
    , _editor(new AvatarImageEditor(this))
    , _previewLabel(new QLabel(this))
    , _fileLabel(new QLabel(this))
    , _statusLabel(new QLabel(this))
    , _chooseButton(new QPushButton(QStringLiteral("选择图片…"), this))
    , _defaultButton(new QPushButton(QStringLiteral("使用默认头像"), this))
    , _resetButton(new QPushButton(QStringLiteral("重置选区"), this))
    , _cancelButton(new QPushButton(QStringLiteral("取消"), this))
    , _saveButton(new QPushButton(QStringLiteral("保存头像"), this))
    , _outputSize(AvatarImageUtils::StandardAvatarSize)
    , _lastDirectory(QStandardPaths::writableLocation(QStandardPaths::PicturesLocation))
{
    setObjectName(QStringLiteral("AvatarEditDialog"));
    setWindowTitle(QStringLiteral("编辑头像"));
    setModal(true);
    setAcceptDrops(true);
    setMinimumSize(680, 520);
    resize(780, 570);

    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(26, 22, 26, 22);
    rootLayout->setSpacing(16);

    auto *titleLabel = makeTextLabel(QStringLiteral("编辑头像"),
                                     QStringLiteral("avatarDialogTitle"),
                                     this);
    titleLabel->setWordWrap(false);
    auto *subtitleLabel = makeTextLabel(
        QStringLiteral("选择一张图片并调整取景范围。保存后立即在本机生效。"),
        QStringLiteral("avatarDialogSubtitle"),
        this);
    rootLayout->addWidget(titleLabel);
    rootLayout->addWidget(subtitleLabel);

    auto *contentLayout = new QHBoxLayout;
    contentLayout->setSpacing(22);
    contentLayout->addWidget(_editor, 1);

    auto *sidePanel = new QFrame(this);
    sidePanel->setObjectName(QStringLiteral("avatarSidePanel"));
    sidePanel->setFixedWidth(220);
    auto *sideLayout = new QVBoxLayout(sidePanel);
    sideLayout->setContentsMargins(18, 18, 18, 18);
    sideLayout->setSpacing(10);

    auto *previewTitle = makeTextLabel(QStringLiteral("圆形预览"),
                                       QStringLiteral("avatarSectionTitle"),
                                       sidePanel);
    previewTitle->setWordWrap(false);
    sideLayout->addWidget(previewTitle);

    _previewLabel->setObjectName(QStringLiteral("avatarPreview"));
    _previewLabel->setFixedSize(176, 176);
    _previewLabel->setAlignment(Qt::AlignCenter);
    _previewLabel->setAccessibleName(QStringLiteral("头像效果预览"));
    sideLayout->addWidget(_previewLabel, 0, Qt::AlignHCenter);

    _fileLabel->setObjectName(QStringLiteral("avatarFileLabel"));
    _fileLabel->setAlignment(Qt::AlignCenter);
    _fileLabel->setWordWrap(true);
    _fileLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    sideLayout->addWidget(_fileLabel);

    auto *tipsTitle = makeTextLabel(QStringLiteral("调整方法"),
                                    QStringLiteral("avatarSectionTitle"),
                                    sidePanel);
    tipsTitle->setWordWrap(false);
    sideLayout->addSpacing(6);
    sideLayout->addWidget(tipsTitle);
    auto *tips = makeTextLabel(
        QStringLiteral("• 拖动选区内部移动取景\n"
                       "• 拖动四角或四边调整大小\n"
                       "• 滚轮或 +/- 缩放选区\n"
                       "• 方向键微调，双击可还原"),
        QStringLiteral("avatarTips"),
        sidePanel);
    sideLayout->addWidget(tips);
    sideLayout->addStretch(1);

    _chooseButton->setObjectName(QStringLiteral("avatarSecondaryButton"));
    _chooseButton->setCursor(Qt::PointingHandCursor);
    _chooseButton->setMinimumHeight(38);
    _chooseButton->setAccessibleName(QStringLiteral("从本地选择头像图片"));
    sideLayout->addWidget(_chooseButton);
    contentLayout->addWidget(sidePanel);
    rootLayout->addLayout(contentLayout, 1);

    _statusLabel->setObjectName(QStringLiteral("avatarStatusLabel"));
    _statusLabel->setWordWrap(true);
    _statusLabel->setMinimumHeight(22);
    rootLayout->addWidget(_statusLabel);

    auto *footerLayout = new QHBoxLayout;
    footerLayout->setSpacing(10);
    _defaultButton->setObjectName(QStringLiteral("avatarTextButton"));
    _resetButton->setObjectName(QStringLiteral("avatarTextButton"));
    _cancelButton->setObjectName(QStringLiteral("avatarSecondaryButton"));
    _saveButton->setObjectName(QStringLiteral("avatarPrimaryButton"));
    for (QPushButton *button : {_defaultButton, _resetButton,
                                _cancelButton, _saveButton}) {
        button->setCursor(Qt::PointingHandCursor);
        button->setMinimumHeight(38);
    }
    _saveButton->setDefault(true);
    footerLayout->addWidget(_defaultButton);
    footerLayout->addWidget(_resetButton);
    footerLayout->addStretch(1);
    footerLayout->addWidget(_cancelButton);
    footerLayout->addWidget(_saveButton);
    rootLayout->addLayout(footerLayout);

    setStyleSheet(QStringLiteral(R"(
        QDialog#AvatarEditDialog {
            background-color: #f4f6f9;
        }
        QLabel#avatarDialogTitle {
            color: #162033;
            font-size: 22px;
            font-weight: 600;
        }
        QLabel#avatarDialogSubtitle {
            color: #667085;
            font-size: 13px;
        }
        QFrame#avatarSidePanel {
            background-color: #ffffff;
            border: 1px solid #e1e6ee;
            border-radius: 12px;
        }
        QLabel#avatarSectionTitle {
            color: #27364f;
            font-size: 14px;
            font-weight: 600;
        }
        QLabel#avatarFileLabel {
            color: #667085;
            font-size: 12px;
            padding: 2px;
        }
        QLabel#avatarTips {
            color: #667085;
            font-size: 12px;
        }
        QLabel#avatarStatusLabel {
            color: #475467;
            font-size: 12px;
        }
        QPushButton#avatarPrimaryButton {
            color: white;
            background-color: #07C160;
            border: 1px solid #07C160;
            border-radius: 7px;
            padding: 0 20px;
            font-weight: 600;
        }
        QPushButton#avatarPrimaryButton:hover {
            background-color: #06AD56;
        }
        QPushButton#avatarPrimaryButton:pressed {
            background-color: #059A4C;
        }
        QPushButton#avatarSecondaryButton {
            color: #27364f;
            background-color: #ffffff;
            border: 1px solid #d5dfda;
            border-radius: 7px;
            padding: 0 16px;
        }
        QPushButton#avatarSecondaryButton:hover {
            background-color: #edf8f2;
            border-color: #a9ddc2;
        }
        QPushButton#avatarTextButton {
            color: #4b5d78;
            background-color: transparent;
            border: none;
            padding: 0 10px;
        }
        QPushButton#avatarTextButton:hover {
            color: #087a43;
            background-color: #e2f5ea;
            border-radius: 7px;
        }
    )"));

    connect(_chooseButton, &QPushButton::clicked, this, &AvatarEditDialog::chooseImage);
    connect(_defaultButton, &QPushButton::clicked,
            this, &AvatarEditDialog::useDefaultAvatar);
    connect(_resetButton, &QPushButton::clicked,
            this, &AvatarEditDialog::resetCrop);
    connect(_cancelButton, &QPushButton::clicked, this, &QDialog::reject);
    connect(_saveButton, &QPushButton::clicked, this, &AvatarEditDialog::submit);
    connect(_editor, &AvatarImageEditor::croppedImageChanged,
            this, &AvatarEditDialog::updatePreview);

    const QImage image = initialImage.isNull() ? AvatarStore::defaultAvatarImage()
                                               : initialImage;
    _editor->setImage(image);
    _fileLabel->setText(initialImage.isNull()
                            ? QStringLiteral("当前：默认头像")
                            : QStringLiteral("当前头像"));
    setStatus(QStringLiteral("支持 %1；每个图片最大 20 MB。")
                  .arg(AvatarImageUtils::supportedFormatsText()));
    updatePreview();
}

void AvatarEditDialog::setImageAcceptor(ImageAcceptor acceptor)
{
    _acceptor = std::move(acceptor);
}

void AvatarEditDialog::setOutputSize(int outputSize)
{
    if (outputSize > 0) {
        _outputSize = outputSize;
        updatePreview();
    }
}

int AvatarEditDialog::outputSize() const
{
    return _outputSize;
}

QImage AvatarEditDialog::acceptedImage() const
{
    return _acceptedImage;
}

void AvatarEditDialog::loadImageFile(const QString &filePath)
{
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const AvatarImageUtils::LoadResult loaded = AvatarImageUtils::loadFromFile(filePath);
    QApplication::restoreOverrideCursor();

    if (!loaded.isValid()) {
        setStatus(loaded.error, true);
        return;
    }

    _lastDirectory = QFileInfo(filePath).absolutePath();
    _editor->setImage(loaded.image);
    _fileLabel->setText(QStringLiteral("已选择：%1").arg(QFileInfo(filePath).fileName()));
    setStatus(QStringLiteral("图片已载入，拖动裁剪框选择最终头像范围。"));
    updatePreview();
}

void AvatarEditDialog::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls()) {
        const QList<QUrl> urls = event->mimeData()->urls();
        for (const QUrl &url : urls) {
            if (url.isLocalFile()) {
                event->acceptProposedAction();
                return;
            }
        }
    }
    event->ignore();
}

void AvatarEditDialog::dropEvent(QDropEvent *event)
{
    for (const QUrl &url : event->mimeData()->urls()) {
        if (url.isLocalFile()) {
            loadImageFile(url.toLocalFile());
            event->acceptProposedAction();
            return;
        }
    }
    event->ignore();
}

void AvatarEditDialog::chooseImage()
{
    const QString initialDirectory =
        QFileInfo(_lastDirectory).isDir() ? _lastDirectory : QDir::homePath();
    const QString filePath = QFileDialog::getOpenFileName(
        this,
        QStringLiteral("选择头像图片"),
        initialDirectory,
        AvatarImageUtils::fileDialogFilter());
    if (!filePath.isEmpty()) {
        loadImageFile(filePath);
    }
}

void AvatarEditDialog::useDefaultAvatar()
{
    const QImage defaultImage = AvatarStore::defaultAvatarImage();
    if (!_editor->setImage(defaultImage)) {
        setStatus(QStringLiteral("默认头像资源不可用"), true);
        return;
    }
    _fileLabel->setText(QStringLiteral("当前：默认头像"));
    setStatus(QStringLiteral("已恢复默认头像取景，点击“保存头像”后生效。"));
    updatePreview();
}

void AvatarEditDialog::resetCrop()
{
    _editor->resetCrop();
    setStatus(QStringLiteral("裁剪选区已恢复到图片中央。"));
    updatePreview();
}

void AvatarEditDialog::updatePreview()
{
    if (!_previewLabel) {
        return;
    }
    const QImage previewImage = _editor->croppedImage(176);
    _previewLabel->setPixmap(
        AvatarImageUtils::circularPixmap(previewImage,
                                         _previewLabel->size(),
                                         devicePixelRatioF()));
}

void AvatarEditDialog::submit()
{
    if (!_editor->hasImage()) {
        setStatus(QStringLiteral("请先选择一张头像图片。"), true);
        return;
    }

    const QImage result = _editor->croppedImage(_outputSize);
    if (result.isNull()) {
        setStatus(QStringLiteral("无法生成头像，请调整裁剪范围后重试。"), true);
        return;
    }

    if (_acceptor) {
        QString error;
        if (!_acceptor(result, &error)) {
            setStatus(error.isEmpty() ? QStringLiteral("头像保存失败，请重试。") : error,
                      true);
            return;
        }
    }

    _acceptedImage = result;
    setStatus(QStringLiteral("头像已保存。"));
    emit imageAccepted(result);
    accept();
}

void AvatarEditDialog::setStatus(const QString &message, bool error)
{
    _statusLabel->setText(message);
    _statusLabel->setStyleSheet(error ? QStringLiteral("color: #c4323f;")
                                     : QStringLiteral("color: #667085;"));
}
