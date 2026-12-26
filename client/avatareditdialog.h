#ifndef AVATAREDITDIALOG_H
#define AVATAREDITDIALOG_H

#include <QDialog>
#include <QImage>

#include <functional>

class AvatarImageEditor;
class QLabel;
class QPushButton;

/**
 * @brief 可复用的头像编辑对话框。
 *
 * 对话框不直接访问网络或本地存储。调用方可以注入 ImageAcceptor，在对话框
 * 关闭前完成本地保存、校验或后续业务处理；未注入时只返回裁剪后的 QImage。
 */
class AvatarEditDialog : public QDialog
{
    Q_OBJECT

public:
    using ImageAcceptor = std::function<bool(const QImage &image, QString *error)>;

    explicit AvatarEditDialog(const QImage &initialImage, QWidget *parent = nullptr);

    void setImageAcceptor(ImageAcceptor acceptor);
    void setOutputSize(int outputSize);
    int outputSize() const;
    QImage acceptedImage() const;

    void loadImageFile(const QString &filePath);

signals:
    void imageAccepted(const QImage &image);

protected:
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private slots:
    void chooseImage();
    void useDefaultAvatar();
    void resetCrop();
    void updatePreview();
    void submit();

private:
    void setStatus(const QString &message, bool error = false);

    AvatarImageEditor *_editor;
    QLabel *_previewLabel;
    QLabel *_fileLabel;
    QLabel *_statusLabel;
    QPushButton *_chooseButton;
    QPushButton *_defaultButton;
    QPushButton *_resetButton;
    QPushButton *_cancelButton;
    QPushButton *_saveButton;
    ImageAcceptor _acceptor;
    QImage _acceptedImage;
    int _outputSize;
    QString _lastDirectory;
};

#endif // AVATAREDITDIALOG_H
