#ifndef AVATARSTORE_H
#define AVATARSTORE_H

#include <QImage>
#include <QString>

/**
 * @brief 当前用户头像的本地存储。
 *
 * 头像按 UID 存放在应用数据目录，写入时使用 QSaveFile 保证旧头像不会因
 * 中途失败而被破坏。该类不发起任何网络请求。
 */
class AvatarStore
{
public:
    AvatarStore();
    explicit AvatarStore(const QString &avatarDirectory);

    QString directory() const;
    QString avatarPathForUser(int uid) const;
    bool hasValidCustomAvatar(int uid) const;

    QImage loadForUser(int uid,
                       QString *resolvedPath = nullptr,
                       QString *warning = nullptr) const;
    bool saveForUser(int uid, const QImage &image, QString *error = nullptr) const;

    static QString defaultAvatarPath();
    static QImage defaultAvatarImage();

private:
    QString _avatarDirectory;
};

#endif // AVATARSTORE_H
