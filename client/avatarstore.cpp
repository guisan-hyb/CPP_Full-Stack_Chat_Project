#include "avatarstore.h"

#include "avatarimageutils.h"

#include <QDir>
#include <QFileInfo>
#include <QImageWriter>
#include <QSaveFile>
#include <QStandardPaths>

namespace {

QString fileNameForUser(int uid)
{
    return QStringLiteral("avatar_%1.png").arg(uid);
}

} // namespace

AvatarStore::AvatarStore()
    : AvatarStore(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
                  + QStringLiteral("/avatars"))
{
}

AvatarStore::AvatarStore(const QString &avatarDirectory)
    : _avatarDirectory(QDir::cleanPath(avatarDirectory))
{
}

QString AvatarStore::directory() const
{
    return _avatarDirectory;
}

QString AvatarStore::avatarPathForUser(int uid) const
{
    if (uid <= 0 || _avatarDirectory.isEmpty()) {
        return {};
    }
    return QDir(_avatarDirectory).filePath(fileNameForUser(uid));
}

bool AvatarStore::hasValidCustomAvatar(int uid) const
{
    const QString path = avatarPathForUser(uid);
    return !path.isEmpty()
        && QFileInfo::exists(path)
        && AvatarImageUtils::loadFromFile(path).isValid();
}

QImage AvatarStore::loadForUser(int uid,
                                QString *resolvedPath,
                                QString *warning) const
{
    const QString customPath = avatarPathForUser(uid);
    if (!customPath.isEmpty() && QFileInfo::exists(customPath)) {
        AvatarImageUtils::LoadResult loaded = AvatarImageUtils::loadFromFile(customPath);
        if (loaded.isValid()) {
            if (resolvedPath) {
                *resolvedPath = customPath;
            }
            if (warning) {
                warning->clear();
            }
            return loaded.image;
        }
        if (warning) {
            *warning = QStringLiteral("本地头像无法读取，已使用默认头像：%1")
                           .arg(loaded.error);
        }
    } else if (warning) {
        warning->clear();
    }

    if (resolvedPath) {
        *resolvedPath = defaultAvatarPath();
    }
    return defaultAvatarImage();
}

bool AvatarStore::saveForUser(int uid, const QImage &image, QString *error) const
{
    if (uid <= 0) {
        if (error) {
            *error = QStringLiteral("用户标识无效，无法保存头像");
        }
        return false;
    }
    if (_avatarDirectory.isEmpty()) {
        if (error) {
            *error = QStringLiteral("无法确定本地头像存储目录");
        }
        return false;
    }

    const QImage normalized =
        AvatarImageUtils::normalizeSquare(image, AvatarImageUtils::StandardAvatarSize);
    if (normalized.isNull()) {
        if (error) {
            *error = QStringLiteral("裁剪结果无效，无法保存头像");
        }
        return false;
    }

    if (!QDir().mkpath(_avatarDirectory)) {
        if (error) {
            *error = QStringLiteral("无法创建头像存储目录，请检查磁盘空间和目录权限");
        }
        return false;
    }

    QSaveFile file(avatarPathForUser(uid));
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) {
            *error = QStringLiteral("无法写入头像文件：%1").arg(file.errorString());
        }
        return false;
    }

    QImageWriter writer(&file, "png");
    if (!writer.write(normalized)) {
        const QString writerError = writer.errorString();
        file.cancelWriting();
        if (error) {
            *error = QStringLiteral("头像编码失败：%1").arg(writerError);
        }
        return false;
    }
    if (!file.commit()) {
        if (error) {
            *error = QStringLiteral("头像保存失败：%1").arg(file.errorString());
        }
        return false;
    }

    if (error) {
        error->clear();
    }
    return true;
}

QString AvatarStore::defaultAvatarPath()
{
    return QStringLiteral(":/res/head_1.jpg");
}

QImage AvatarStore::defaultAvatarImage()
{
    QImage image(defaultAvatarPath());
    if (!image.isNull()) {
        return image.convertToFormat(QImage::Format_ARGB32);
    }

    // 资源未打包时仍返回可绘制的占位头像，保证界面不出现空头像。
    QImage fallback(AvatarImageUtils::StandardAvatarSize,
                    AvatarImageUtils::StandardAvatarSize,
                    QImage::Format_ARGB32);
    fallback.fill(QColor(QStringLiteral("#5b6b82")));
    return fallback;
}
