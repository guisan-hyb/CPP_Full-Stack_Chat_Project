#ifndef AVATARIMAGEUTILS_H
#define AVATARIMAGEUTILS_H

#include <QImage>
#include <QPixmap>
#include <QSize>
#include <QString>
#include <QStringList>

/**
 * @brief 头像图片的通用校验、规范化和展示工具。
 *
 * 这些函数不依赖页面或网络，可供头像编辑器、页面预览和后续上传链路复用。
 */
class AvatarImageUtils final
{
public:
    static constexpr qint64 MaxFileBytes = 20 * 1024 * 1024;
    static constexpr int MaxSourceSide = 12000;
    static constexpr qint64 MaxSourcePixels = 50LL * 1000 * 1000;
    static constexpr int StandardAvatarSize = 512;

    struct LoadResult {
        QImage image;
        QString error;

        bool isValid() const
        {
            return !image.isNull();
        }
    };

    static LoadResult loadFromFile(const QString &filePath);
    static QString fileDialogFilter();
    static QStringList supportedDisplayFormats();
    static QString supportedFormatsText();
    static bool isAllowedFormat(const QString &format);

    /**
     * 居中裁成正方形，再以平滑插值生成指定尺寸的头像。
     */
    static QImage normalizeSquare(const QImage &image,
                                  int outputSize = StandardAvatarSize);

    /**
     * 生成抗锯齿的圆形头像。返回值设置了设备像素比，可直接交给 QLabel。
     */
    static QPixmap circularPixmap(const QImage &image,
                                  const QSize &logicalSize,
                                  qreal devicePixelRatio = 1.0);
    static QPixmap roundedPixmap(const QPixmap &pixmap,
                                 const QSize &logicalSize,
                                 qreal cornerRadius = 10.0,
                                 qreal devicePixelRatio = 1.0);
};

#endif // AVATARIMAGEUTILS_H
