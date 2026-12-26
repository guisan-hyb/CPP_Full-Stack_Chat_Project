#include "avatarimageutils.h"

#include <QFileInfo>
#include <QImageReader>
#include <QPainter>
#include <QPainterPath>

namespace {

QImage centerCropSquare(const QImage &image)
{
    if (image.isNull()) {
        return {};
    }

    const int side = qMin(image.width(), image.height());
    const int x = (image.width() - side) / 2;
    const int y = (image.height() - side) / 2;
    return image.copy(x, y, side, side);
}

} // namespace

bool AvatarImageUtils::isAllowedFormat(const QString &format)
{
    const QString normalized = format.trimmed().toLower();
    return normalized == QStringLiteral("png")
        || normalized == QStringLiteral("jpg")
        || normalized == QStringLiteral("jpeg")
        || normalized == QStringLiteral("bmp")
        || normalized == QStringLiteral("webp");
}

AvatarImageUtils::LoadResult AvatarImageUtils::loadFromFile(const QString &filePath)
{
    LoadResult result;
    const QFileInfo fileInfo(filePath);
    if (filePath.isEmpty() || !fileInfo.exists() || !fileInfo.isFile()) {
        result.error = QStringLiteral("图片文件不存在");
        return result;
    }
    if (!fileInfo.isReadable()) {
        result.error = QStringLiteral("图片文件不可读取");
        return result;
    }
    if (fileInfo.size() <= 0) {
        result.error = QStringLiteral("图片文件为空");
        return result;
    }
    if (fileInfo.size() > MaxFileBytes) {
        result.error = QStringLiteral("图片不能超过 20 MB");
        return result;
    }

    QImageReader reader(filePath);
    reader.setDecideFormatFromContent(true);
    reader.setAutoTransform(true);

    const QByteArray rawFormat = reader.format().trimmed().toLower();
    if (rawFormat.isEmpty()) {
        result.error = QStringLiteral("无法识别图片格式，请选择 PNG、JPEG、BMP 或 WebP 图片");
        return result;
    }
    if (!isAllowedFormat(QString::fromLatin1(rawFormat))) {
        result.error = QStringLiteral("不支持该图片格式，请选择 PNG、JPEG、BMP 或 WebP 图片");
        return result;
    }

    const QSize dimensions = reader.size();
    if (!dimensions.isValid() || dimensions.width() <= 0 || dimensions.height() <= 0) {
        result.error = QStringLiteral("无法读取图片尺寸，文件可能已损坏");
        return result;
    }
    if (dimensions.width() > MaxSourceSide || dimensions.height() > MaxSourceSide) {
        result.error = QStringLiteral("图片长或宽不能超过 12000 像素");
        return result;
    }
    const qint64 pixelCount = static_cast<qint64>(dimensions.width()) * dimensions.height();
    if (pixelCount > MaxSourcePixels) {
        result.error = QStringLiteral("图片像素总量过大，请选择尺寸更小的图片");
        return result;
    }

    result.image = reader.read();
    if (result.image.isNull()) {
        result.error = QStringLiteral("图片解码失败，文件可能已损坏");
        return result;
    }
    if (result.image.width() > MaxSourceSide || result.image.height() > MaxSourceSide) {
        result.image = QImage();
        result.error = QStringLiteral("图片长或宽不能超过 12000 像素");
        return result;
    }
    const qint64 decodedPixels =
        static_cast<qint64>(result.image.width()) * result.image.height();
    if (decodedPixels > MaxSourcePixels) {
        result.image = QImage();
        result.error = QStringLiteral("图片像素总量过大，请选择尺寸更小的图片");
    }
    return result;
}

QString AvatarImageUtils::fileDialogFilter()
{
    struct FormatOption {
        const char *readerName;
        const char *displayName;
        const char *patterns;
    };
    const FormatOption options[] = {
        {"png", "PNG", "*.png"},
        {"jpeg", "JPEG", "*.jpg *.jpeg"},
        {"bmp", "BMP", "*.bmp"},
        {"webp", "WebP", "*.webp"}
    };

    QList<QByteArray> readable = QImageReader::supportedImageFormats();
    QStringList allPatterns;
    QStringList filters;
    for (const FormatOption &option : options) {
        QByteArray readerName(option.readerName);
        if (readerName == "jpeg") {
            const bool readableAsJpeg = readable.contains("jpeg") || readable.contains("jpg");
            if (!readableAsJpeg) {
                continue;
            }
        } else if (!readable.contains(readerName)) {
            continue;
        }

        const QString patterns = QString::fromLatin1(option.patterns);
        allPatterns.append(patterns);
        filters.append(QStringLiteral("%1 图片 (%2)")
                           .arg(QString::fromLatin1(option.displayName), patterns));
    }
    if (allPatterns.isEmpty()) {
        return {};
    }

    QStringList result;
    result.append(QStringLiteral("图片文件 (%1)").arg(allPatterns.join(QLatin1Char(' '))));
    result.append(filters);
    return result.join(QStringLiteral(";;"));
}

QStringList AvatarImageUtils::supportedDisplayFormats()
{
    const QList<QByteArray> readable = QImageReader::supportedImageFormats();
    QStringList result;
    if (readable.contains("png")) {
        result.append(QStringLiteral("PNG"));
    }
    if (readable.contains("jpeg") || readable.contains("jpg")) {
        result.append(QStringLiteral("JPEG"));
    }
    if (readable.contains("bmp")) {
        result.append(QStringLiteral("BMP"));
    }
    if (readable.contains("webp")) {
        result.append(QStringLiteral("WebP"));
    }
    return result;
}

QString AvatarImageUtils::supportedFormatsText()
{
    const QStringList formats = supportedDisplayFormats();
    return formats.isEmpty() ? QStringLiteral("可用图片格式") : formats.join(QStringLiteral("、"));
}

QImage AvatarImageUtils::normalizeSquare(const QImage &image, int outputSize)
{
    if (image.isNull() || outputSize <= 0) {
        return {};
    }

    QImage square = centerCropSquare(image);
    if (square.width() != outputSize || square.height() != outputSize) {
        square = square.scaled(outputSize,
                               outputSize,
                               Qt::IgnoreAspectRatio,
                               Qt::SmoothTransformation);
    }
    return square.convertToFormat(QImage::Format_ARGB32);
}

QPixmap AvatarImageUtils::circularPixmap(const QImage &image,
                                         const QSize &logicalSize,
                                         qreal devicePixelRatio)
{
    if (image.isNull() || !logicalSize.isValid()
        || logicalSize.width() <= 0 || logicalSize.height() <= 0) {
        return {};
    }

    const qreal ratio = devicePixelRatio > 0.0 ? devicePixelRatio : 1.0;
    const QSize pixelSize(qMax(1, qRound(logicalSize.width() * ratio)),
                          qMax(1, qRound(logicalSize.height() * ratio)));
    const QImage square = normalizeSquare(image, qMax(pixelSize.width(), pixelSize.height()));
    const QImage expanded = square.scaled(pixelSize,
                                          Qt::KeepAspectRatioByExpanding,
                                          Qt::SmoothTransformation);
    const QImage fitted = expanded.copy((expanded.width() - pixelSize.width()) / 2,
                                        (expanded.height() - pixelSize.height()) / 2,
                                        pixelSize.width(),
                                        pixelSize.height());

    QImage canvas(pixelSize, QImage::Format_ARGB32_Premultiplied);
    canvas.fill(Qt::transparent);

    QPainter painter(&canvas);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    QPainterPath clipPath;
    clipPath.addEllipse(QRectF(QPointF(0.0, 0.0), QSizeF(pixelSize)));
    painter.setClipPath(clipPath);
    painter.drawImage(QRect(QPoint(0, 0), pixelSize), fitted);
    painter.end();

    QPixmap pixmap = QPixmap::fromImage(canvas);
    pixmap.setDevicePixelRatio(ratio);
    return pixmap;
}

QPixmap AvatarImageUtils::roundedPixmap(const QPixmap &pixmap,
                                        const QSize &logicalSize,
                                        qreal cornerRadius,
                                        qreal devicePixelRatio)
{
    if (pixmap.isNull() || !logicalSize.isValid()
        || logicalSize.width() <= 0 || logicalSize.height() <= 0) {
        return {};
    }

    const qreal ratio = devicePixelRatio > 0.0 ? devicePixelRatio : 1.0;
    const QSize pixelSize(qMax(1, qRound(logicalSize.width() * ratio)),
                          qMax(1, qRound(logicalSize.height() * ratio)));
    const QImage square = normalizeSquare(pixmap.toImage(),
                                          qMax(pixelSize.width(), pixelSize.height()));
    QImage canvas(pixelSize, QImage::Format_ARGB32_Premultiplied);
    canvas.fill(Qt::transparent);

    QPainter painter(&canvas);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    QPainterPath clipPath;
    const qreal radius = qBound<qreal>(0.0, cornerRadius * ratio,
                                       qMin(pixelSize.width(), pixelSize.height()) / 2.0);
    clipPath.addRoundedRect(QRectF(QPointF(0.0, 0.0), QSizeF(pixelSize)),
                            radius, radius);
    painter.setClipPath(clipPath);
    painter.drawImage(QRect(QPoint(0, 0), pixelSize),
                      square.scaled(pixelSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
    painter.end();

    QPixmap result = QPixmap::fromImage(canvas);
    result.setDevicePixelRatio(ratio);
    return result;
}
