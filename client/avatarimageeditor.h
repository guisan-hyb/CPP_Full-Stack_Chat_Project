#ifndef AVATARIMAGEEDITOR_H
#define AVATARIMAGEEDITOR_H

#include <QImage>
#include <QRectF>
#include <QWidget>

/**
 * @brief 可复用的正方形头像裁剪画布。
 *
 * 支持拖动选区、拖动四角或四边缩放、滚轮缩放选区，以及方向键微调。
 * 组件只保存原图和裁剪状态，不读写文件，也不访问网络。
 */
class AvatarImageEditor : public QWidget
{
    Q_OBJECT

public:
    explicit AvatarImageEditor(QWidget *parent = nullptr);

    bool setImage(const QImage &image);
    void clearImage();
    bool hasImage() const;

    QImage croppedImage(int outputSize = 512) const;
    QRectF cropRectInImage() const;
    QRectF displayedImageRect() const;
    qreal minimumCropSide() const;

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

public slots:
    void resetCrop();

signals:
    void croppedImageChanged();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    enum class DragMode {
        None,
        Move,
        TopLeft,
        TopRight,
        BottomLeft,
        BottomRight,
        Left,
        Right,
        Top,
        Bottom
    };

    QRectF cropRectInWidget() const;
    QPointF widgetToImage(const QPointF &point) const;
    DragMode hitTest(const QPointF &widgetPoint) const;
    Qt::CursorShape cursorForMode(DragMode mode) const;
    void updateCropFromDrag(const QPointF &widgetPoint);
    void resizeCropAroundCenter(qreal factor);
    void moveCropBy(const QPointF &delta);
    void setCropRect(const QRectF &cropRect);

    QImage _image;
    QRectF _cropRect;
    DragMode _dragMode;
    QPointF _dragStartPoint;
    QRectF _dragStartCrop;
};

#endif // AVATARIMAGEEDITOR_H
