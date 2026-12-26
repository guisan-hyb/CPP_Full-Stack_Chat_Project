#include "avatarimageeditor.h"

#include "avatarimageutils.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace {

constexpr qreal kCanvasMargin = 18.0;
constexpr qreal kHandleHitRadius = 11.0;
constexpr qreal kHandleSize = 8.0;

bool nearlyEqual(qreal left, qreal right)
{
    return std::abs(left - right) < 0.01;
}

bool nearlyEqual(const QRectF &left, const QRectF &right)
{
    return nearlyEqual(left.x(), right.x())
        && nearlyEqual(left.y(), right.y())
        && nearlyEqual(left.width(), right.width())
        && nearlyEqual(left.height(), right.height());
}

} // namespace

AvatarImageEditor::AvatarImageEditor(QWidget *parent)
    : QWidget(parent)
    , _dragMode(DragMode::None)
{
    setAcceptDrops(false);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setMinimumSize(minimumSizeHint());
    setAccessibleName(QStringLiteral("头像裁剪区域"));
    setAccessibleDescription(
        QStringLiteral("拖动裁剪框移动选区，拖动四角或四边调整大小，滚轮缩放选区"));
}

bool AvatarImageEditor::setImage(const QImage &image)
{
    if (image.isNull()) {
        return false;
    }

    _image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    _dragMode = DragMode::None;
    resetCrop();
    updateGeometry();
    return true;
}

void AvatarImageEditor::clearImage()
{
    _image = QImage();
    _cropRect = QRectF();
    _dragMode = DragMode::None;
    unsetCursor();
    update();
    emit croppedImageChanged();
}

bool AvatarImageEditor::hasImage() const
{
    return !_image.isNull();
}

QImage AvatarImageEditor::croppedImage(int outputSize) const
{
    if (_image.isNull() || outputSize <= 0) {
        return {};
    }

    QRect area = _cropRect.toAlignedRect().intersected(_image.rect());
    if (!area.isValid() || area.width() <= 0 || area.height() <= 0) {
        return {};
    }
    return AvatarImageUtils::normalizeSquare(_image.copy(area), outputSize);
}

QRectF AvatarImageEditor::cropRectInImage() const
{
    return _cropRect;
}

QRectF AvatarImageEditor::displayedImageRect() const
{
    if (_image.isNull() || width() <= 0 || height() <= 0) {
        return {};
    }

    const qreal margin = qMin(kCanvasMargin, qMin(width(), height()) / 12.0);
    const QRectF available = QRectF(rect()).adjusted(margin, margin, -margin, -margin);
    if (available.width() <= 0.0 || available.height() <= 0.0) {
        return {};
    }

    const qreal scale = qMin(available.width() / _image.width(),
                             available.height() / _image.height());
    const QSizeF fitted(_image.width() * scale, _image.height() * scale);
    return QRectF(available.center().x() - fitted.width() / 2.0,
                  available.center().y() - fitted.height() / 2.0,
                  fitted.width(),
                  fitted.height());
}

QSize AvatarImageEditor::sizeHint() const
{
    return QSize(430, 430);
}

QSize AvatarImageEditor::minimumSizeHint() const
{
    return QSize(300, 300);
}

void AvatarImageEditor::resetCrop()
{
    if (_image.isNull()) {
        return;
    }

    const qreal side = qMin(_image.width(), _image.height());
    const QRectF centered((_image.width() - side) / 2.0,
                          (_image.height() - side) / 2.0,
                          side,
                          side);
    setCropRect(centered);
}

void AvatarImageEditor::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const QRectF canvas = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    QPainterPath background;
    background.addRoundedRect(canvas, 12.0, 12.0);
    painter.fillPath(background, QColor(QStringLiteral("#20242b")));

    if (_image.isNull()) {
        painter.setPen(QColor(QStringLiteral("#8791a1")));
        QFont font = painter.font();
        font.setPointSize(11);
        painter.setFont(font);
        painter.drawText(rect(), Qt::AlignCenter,
                         QStringLiteral("请选择一张图片\n支持 %1")
                             .arg(AvatarImageUtils::supportedFormatsText()));
        return;
    }

    const QRectF imageRect = displayedImageRect();
    const QRectF cropRect = cropRectInWidget();
    painter.save();
    painter.setClipPath(background);
    painter.drawImage(imageRect, _image);

    QPainterPath mask;
    mask.setFillRule(Qt::OddEvenFill);
    mask.addRect(canvas);
    mask.addRect(cropRect);
    painter.fillPath(mask, QColor(10, 14, 20, 155));

    // 头像最终按圆形展示，圆形辅助线帮助用户判断边缘是否会被裁掉。
    painter.setPen(QPen(QColor(255, 255, 255, 190), 1.4));
    painter.setBrush(Qt::NoBrush);
    painter.drawEllipse(cropRect.adjusted(1.0, 1.0, -1.0, -1.0));

    painter.setPen(QPen(QColor(255, 255, 255, 220), 2.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(cropRect);

    // 三等分参考线。
    painter.setPen(QPen(QColor(255, 255, 255, 75), 1.0));
    for (int i = 1; i <= 2; ++i) {
        const qreal ratio = i / 3.0;
        const qreal x = cropRect.left() + cropRect.width() * ratio;
        const qreal y = cropRect.top() + cropRect.height() * ratio;
        painter.drawLine(QPointF(x, cropRect.top()), QPointF(x, cropRect.bottom()));
        painter.drawLine(QPointF(cropRect.left(), y), QPointF(cropRect.right(), y));
    }
    painter.restore();

    const QPointF handles[] = {
        cropRect.topLeft(),
        cropRect.topRight(),
        cropRect.bottomLeft(),
        cropRect.bottomRight(),
        QPointF(cropRect.center().x(), cropRect.top()),
        QPointF(cropRect.center().x(), cropRect.bottom()),
        QPointF(cropRect.left(), cropRect.center().y()),
        QPointF(cropRect.right(), cropRect.center().y())
    };
    for (const QPointF &point : handles) {
        const QRectF handle(point.x() - kHandleSize / 2.0,
                            point.y() - kHandleSize / 2.0,
                            kHandleSize,
                            kHandleSize);
        painter.setPen(QPen(QColor(QStringLiteral("#07C160")), 1.0));
        painter.setBrush(QColor(Qt::white));
        painter.drawRoundedRect(handle, 2.0, 2.0);
    }
}

void AvatarImageEditor::mousePressEvent(QMouseEvent *event)
{
    if (!_image.isNull() && event->button() == Qt::LeftButton) {
        _dragMode = hitTest(event->position());
        if (_dragMode != DragMode::None) {
            _dragStartPoint = event->position();
            _dragStartCrop = _cropRect;
            setCursor(cursorForMode(_dragMode));
            event->accept();
            return;
        }
    }
    QWidget::mousePressEvent(event);
}

void AvatarImageEditor::mouseMoveEvent(QMouseEvent *event)
{
    if (_dragMode != DragMode::None) {
        updateCropFromDrag(event->position());
        event->accept();
        return;
    }

    setCursor(cursorForMode(hitTest(event->position())));
    QWidget::mouseMoveEvent(event);
}

void AvatarImageEditor::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && _dragMode != DragMode::None) {
        updateCropFromDrag(event->position());
        _dragMode = DragMode::None;
        setCursor(cursorForMode(hitTest(event->position())));
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void AvatarImageEditor::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && !_image.isNull()) {
        resetCrop();
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

void AvatarImageEditor::wheelEvent(QWheelEvent *event)
{
    if (_image.isNull() || event->angleDelta().y() == 0) {
        QWidget::wheelEvent(event);
        return;
    }

    // 向上滚动会缩小选中的原图区域，效果相当于放大头像内容。
    const qreal factor = event->angleDelta().y() > 0 ? 0.90 : (1.0 / 0.90);
    resizeCropAroundCenter(factor);
    event->accept();
}

void AvatarImageEditor::keyPressEvent(QKeyEvent *event)
{
    if (_image.isNull()) {
        QWidget::keyPressEvent(event);
        return;
    }

    const qreal step = qMax<qreal>(1.0, minimumCropSide() / 3.0);
    switch (event->key()) {
    case Qt::Key_Left:
        moveCropBy(QPointF(-step, 0.0));
        break;
    case Qt::Key_Right:
        moveCropBy(QPointF(step, 0.0));
        break;
    case Qt::Key_Up:
        moveCropBy(QPointF(0.0, -step));
        break;
    case Qt::Key_Down:
        moveCropBy(QPointF(0.0, step));
        break;
    case Qt::Key_Plus:
    case Qt::Key_Equal:
        resizeCropAroundCenter(0.90);
        break;
    case Qt::Key_Minus:
        resizeCropAroundCenter(1.0 / 0.90);
        break;
    case Qt::Key_0:
        resetCrop();
        break;
    default:
        QWidget::keyPressEvent(event);
        return;
    }
    event->accept();
}

void AvatarImageEditor::leaveEvent(QEvent *event)
{
    if (_dragMode == DragMode::None) {
        unsetCursor();
    }
    QWidget::leaveEvent(event);
}

QRectF AvatarImageEditor::cropRectInWidget() const
{
    const QRectF imageRect = displayedImageRect();
    if (_image.isNull() || imageRect.isEmpty()) {
        return {};
    }

    const qreal scaleX = imageRect.width() / _image.width();
    const qreal scaleY = imageRect.height() / _image.height();
    return QRectF(imageRect.left() + _cropRect.left() * scaleX,
                  imageRect.top() + _cropRect.top() * scaleY,
                  _cropRect.width() * scaleX,
                  _cropRect.height() * scaleY);
}

QPointF AvatarImageEditor::widgetToImage(const QPointF &point) const
{
    const QRectF imageRect = displayedImageRect();
    if (imageRect.isEmpty() || _image.isNull()) {
        return {};
    }

    return QPointF(
        (point.x() - imageRect.left()) * _image.width() / imageRect.width(),
        (point.y() - imageRect.top()) * _image.height() / imageRect.height());
}

AvatarImageEditor::DragMode AvatarImageEditor::hitTest(const QPointF &widgetPoint) const
{
    if (_image.isNull()) {
        return DragMode::None;
    }

    const QRectF crop = cropRectInWidget();
    if (crop.isEmpty()) {
        return DragMode::None;
    }

    struct Handle {
        DragMode mode;
        QPointF point;
    };
    const Handle handles[] = {
        {DragMode::TopLeft, crop.topLeft()},
        {DragMode::TopRight, crop.topRight()},
        {DragMode::BottomLeft, crop.bottomLeft()},
        {DragMode::BottomRight, crop.bottomRight()},
        {DragMode::Left, QPointF(crop.left(), crop.center().y())},
        {DragMode::Right, QPointF(crop.right(), crop.center().y())},
        {DragMode::Top, QPointF(crop.center().x(), crop.top())},
        {DragMode::Bottom, QPointF(crop.center().x(), crop.bottom())}
    };
    for (const Handle &handle : handles) {
        if (std::abs(widgetPoint.x() - handle.point.x()) <= kHandleHitRadius
            && std::abs(widgetPoint.y() - handle.point.y()) <= kHandleHitRadius) {
            return handle.mode;
        }
    }
    if (crop.contains(widgetPoint)) {
        return DragMode::Move;
    }
    return DragMode::None;
}

Qt::CursorShape AvatarImageEditor::cursorForMode(DragMode mode) const
{
    switch (mode) {
    case DragMode::Move:
        return Qt::SizeAllCursor;
    case DragMode::TopLeft:
    case DragMode::BottomRight:
        return Qt::SizeFDiagCursor;
    case DragMode::TopRight:
    case DragMode::BottomLeft:
        return Qt::SizeBDiagCursor;
    case DragMode::Left:
    case DragMode::Right:
        return Qt::SizeHorCursor;
    case DragMode::Top:
    case DragMode::Bottom:
        return Qt::SizeVerCursor;
    case DragMode::None:
    default:
        return Qt::ArrowCursor;
    }
}

qreal AvatarImageEditor::minimumCropSide() const
{
    if (_image.isNull()) {
        return 1.0;
    }
    return qMin<qreal>(64.0, qMin(_image.width(), _image.height()));
}

void AvatarImageEditor::updateCropFromDrag(const QPointF &widgetPoint)
{
    if (_dragMode == DragMode::None || _image.isNull()) {
        return;
    }

    const QPointF current = widgetToImage(widgetPoint);
    const QPointF start = widgetToImage(_dragStartPoint);
    const QPointF delta = current - start;
    const qreal imageWidth = _image.width();
    const qreal imageHeight = _image.height();
    QRectF next = _dragStartCrop;

    if (_dragMode == DragMode::Move) {
        next.moveTo(qBound<qreal>(0.0,
                                  _dragStartCrop.left() + delta.x(),
                                  imageWidth - _dragStartCrop.width()),
                    qBound<qreal>(0.0,
                                  _dragStartCrop.top() + delta.y(),
                                  imageHeight - _dragStartCrop.height()));
        setCropRect(next);
        return;
    }

    auto resizeFromCorner = [&](const QPointF &anchor, int xDirection, int yDirection) {
        const qreal horizontalRoom = xDirection > 0 ? imageWidth - anchor.x() : anchor.x();
        const qreal verticalRoom = yDirection > 0 ? imageHeight - anchor.y() : anchor.y();
        const qreal maximumSide = qMin(horizontalRoom, verticalRoom);
        const qreal minimumSide = qMin(minimumCropSide(), maximumSide);
        const qreal requestedSide = qMax(std::abs(current.x() - anchor.x()),
                                         std::abs(current.y() - anchor.y()));
        const qreal side = qBound(minimumSide, requestedSide, maximumSide);
        next = QRectF(xDirection > 0 ? anchor.x() : anchor.x() - side,
                      yDirection > 0 ? anchor.y() : anchor.y() - side,
                      side,
                      side);
    };

    switch (_dragMode) {
    case DragMode::TopLeft:
        resizeFromCorner(_dragStartCrop.bottomRight(), -1, -1);
        break;
    case DragMode::TopRight:
        resizeFromCorner(_dragStartCrop.bottomLeft(), 1, -1);
        break;
    case DragMode::BottomLeft:
        resizeFromCorner(_dragStartCrop.topRight(), -1, 1);
        break;
    case DragMode::BottomRight:
        resizeFromCorner(_dragStartCrop.topLeft(), 1, 1);
        break;
    case DragMode::Left: {
        const qreal anchorX = _dragStartCrop.right();
        const qreal centerY = _dragStartCrop.center().y();
        const qreal maximumSide = qMin(anchorX,
                                       2.0 * qMin(centerY, imageHeight - centerY));
        const qreal side = qBound(qMin(minimumCropSide(), maximumSide),
                                  anchorX - current.x(),
                                  maximumSide);
        next = QRectF(anchorX - side, centerY - side / 2.0, side, side);
        break;
    }
    case DragMode::Right: {
        const qreal anchorX = _dragStartCrop.left();
        const qreal centerY = _dragStartCrop.center().y();
        const qreal maximumSide = qMin(imageWidth - anchorX,
                                       2.0 * qMin(centerY, imageHeight - centerY));
        const qreal side = qBound(qMin(minimumCropSide(), maximumSide),
                                  current.x() - anchorX,
                                  maximumSide);
        next = QRectF(anchorX, centerY - side / 2.0, side, side);
        break;
    }
    case DragMode::Top: {
        const qreal anchorY = _dragStartCrop.bottom();
        const qreal centerX = _dragStartCrop.center().x();
        const qreal maximumSide = qMin(anchorY,
                                       2.0 * qMin(centerX, imageWidth - centerX));
        const qreal side = qBound(qMin(minimumCropSide(), maximumSide),
                                  anchorY - current.y(),
                                  maximumSide);
        next = QRectF(centerX - side / 2.0, anchorY - side, side, side);
        break;
    }
    case DragMode::Bottom: {
        const qreal anchorY = _dragStartCrop.top();
        const qreal centerX = _dragStartCrop.center().x();
        const qreal maximumSide = qMin(imageHeight - anchorY,
                                       2.0 * qMin(centerX, imageWidth - centerX));
        const qreal side = qBound(qMin(minimumCropSide(), maximumSide),
                                  current.y() - anchorY,
                                  maximumSide);
        next = QRectF(centerX - side / 2.0, anchorY, side, side);
        break;
    }
    case DragMode::None:
    case DragMode::Move:
        break;
    }
    setCropRect(next);
}

void AvatarImageEditor::resizeCropAroundCenter(qreal factor)
{
    if (_image.isNull()) {
        return;
    }

    const QPointF center = _cropRect.center();
    const qreal imageWidth = _image.width();
    const qreal imageHeight = _image.height();
    const qreal maximumSide = qMin(2.0 * qMin(center.x(), imageWidth - center.x()),
                                   2.0 * qMin(center.y(), imageHeight - center.y()));
    const qreal minimumSide = qMin(minimumCropSide(), maximumSide);
    const qreal side = qBound(minimumSide, _cropRect.width() * factor, maximumSide);
    setCropRect(QRectF(center.x() - side / 2.0,
                       center.y() - side / 2.0,
                       side,
                       side));
}

void AvatarImageEditor::moveCropBy(const QPointF &delta)
{
    if (_image.isNull()) {
        return;
    }

    QRectF next = _cropRect;
    next.moveTo(qBound<qreal>(0.0,
                              _cropRect.left() + delta.x(),
                              _image.width() - _cropRect.width()),
                qBound<qreal>(0.0,
                              _cropRect.top() + delta.y(),
                              _image.height() - _cropRect.height()));
    setCropRect(next);
}

void AvatarImageEditor::setCropRect(const QRectF &cropRect)
{
    if (_image.isNull() || cropRect.isEmpty()) {
        return;
    }
    if (nearlyEqual(_cropRect, cropRect)) {
        return;
    }

    _cropRect = cropRect;
    update();
    emit croppedImageChanged();
}
