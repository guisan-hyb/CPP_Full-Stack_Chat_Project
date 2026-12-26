#include "avatareditdialog.h"
#include "avatarimageeditor.h"
#include "avatarimageutils.h"
#include "avatarstore.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QImageReader>
#include <QImageWriter>
#include <QPushButton>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QWheelEvent>

namespace {

QImage makeSplitImage(int width, int height)
{
    QImage image(width, height, QImage::Format_ARGB32_Premultiplied);
    image.fill(QColor(QStringLiteral("#d83b45")));
    for (int y = 0; y < height; ++y) {
        for (int x = width / 2; x < width; ++x) {
            image.setPixelColor(x, y, QColor(QStringLiteral("#2f73da")));
        }
    }
    return image;
}

bool colorNear(const QColor &actual, const QColor &expected, int tolerance = 8)
{
    return qAbs(actual.red() - expected.red()) <= tolerance
        && qAbs(actual.green() - expected.green()) <= tolerance
        && qAbs(actual.blue() - expected.blue()) <= tolerance;
}

bool writeFile(const QString &path, const QByteArray &data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

} // namespace

class AvatarEditorTest : public QObject
{
    Q_OBJECT

private slots:
    void normalizeCentersAndScales();
    void roundedPixmapMasksCorners();
    void loadValidatesContentSizeAndType();
    void editorCropsMovesAndZoomsWithinBounds();
    void storeSavesAtomicallyAndFallsBack();
    void dialogKeepsOpenWhenAcceptorFails();
};

void AvatarEditorTest::normalizeCentersAndScales()
{
    const QImage source = makeSplitImage(400, 200);
    const QImage normalized =
        AvatarImageUtils::normalizeSquare(source, 100);

    QCOMPARE(normalized.size(), QSize(100, 100));
    QVERIFY(colorNear(normalized.pixelColor(25, 50),
                      QColor(QStringLiteral("#d83b45"))));
    QVERIFY(colorNear(normalized.pixelColor(75, 50),
                      QColor(QStringLiteral("#2f73da"))));

    QVERIFY(AvatarImageUtils::normalizeSquare(QImage(), 512).isNull());
    QVERIFY(AvatarImageUtils::normalizeSquare(source, 0).isNull());
}

void AvatarEditorTest::roundedPixmapMasksCorners()
{
    QImage source(200, 200, QImage::Format_ARGB32);
    source.fill(QColor(QStringLiteral("#07C160")));
    const QPixmap rounded = AvatarImageUtils::roundedPixmap(
        QPixmap::fromImage(source), QSize(100, 100), 18.0, 1.0);
    QCOMPARE(rounded.size(), QSize(100, 100));

    const QImage result = rounded.toImage().convertToFormat(QImage::Format_ARGB32);
    QCOMPARE(result.pixelColor(0, 0).alpha(), 0);
    QCOMPARE(result.pixelColor(99, 99).alpha(), 0);
    QVERIFY(colorNear(result.pixelColor(50, 50),
                      QColor(QStringLiteral("#07C160"))));
}

void AvatarEditorTest::loadValidatesContentSizeAndType()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    const QImage source = makeSplitImage(320, 180);
    for (const QString &suffix : {QStringLiteral("png"),
                                  QStringLiteral("jpg"),
                                  QStringLiteral("bmp")}) {
        const QString path = directory.filePath(QStringLiteral("valid.%1").arg(suffix));
        QVERIFY2(source.save(path), qPrintable(path));
        const AvatarImageUtils::LoadResult result =
            AvatarImageUtils::loadFromFile(path);
        QVERIFY2(result.isValid(), qPrintable(result.error));
        QCOMPARE(result.image.size(), source.size());
    }

    if (QImageWriter::supportedImageFormats().contains("webp")) {
        const QString webpPath = directory.filePath(QStringLiteral("valid.webp"));
        QVERIFY(source.save(webpPath));
        QVERIFY(AvatarImageUtils::loadFromFile(webpPath).isValid());
    }
    const QString filter = AvatarImageUtils::fileDialogFilter();
    QVERIFY(filter.contains(QStringLiteral("*.png")));
    if (!QImageReader::supportedImageFormats().contains("webp")) {
        QVERIFY(!filter.contains(QStringLiteral("*.webp")));
        QVERIFY(!AvatarImageUtils::supportedFormatsText().contains(QStringLiteral("WebP")));
    }

    const QString corruptPath = directory.filePath(QStringLiteral("corrupt.png"));
    QVERIFY(writeFile(corruptPath, QByteArray("not-an-image")));
    const AvatarImageUtils::LoadResult corrupt =
        AvatarImageUtils::loadFromFile(corruptPath);
    QVERIFY(!corrupt.isValid());
    QVERIFY(!corrupt.error.isEmpty());

    const QString svgPath = directory.filePath(QStringLiteral("vector.svg"));
    QVERIFY(writeFile(svgPath,
                      QByteArray("<svg xmlns=\"http://www.w3.org/2000/svg\" "
                                 "width=\"10\" height=\"10\"/>")));
    QVERIFY(!AvatarImageUtils::loadFromFile(svgPath).isValid());

    const QString largePath = directory.filePath(QStringLiteral("large.png"));
    QVERIFY(writeFile(largePath, QByteArray(AvatarImageUtils::MaxFileBytes + 1, '\0')));
    const AvatarImageUtils::LoadResult large =
        AvatarImageUtils::loadFromFile(largePath);
    QVERIFY(!large.isValid());
    QVERIFY(large.error.contains(QStringLiteral("20 MB")));

    const QString widePath = directory.filePath(QStringLiteral("wide.png"));
    QImage wide(AvatarImageUtils::MaxSourceSide + 1, 1, QImage::Format_RGB32);
    wide.fill(Qt::white);
    QVERIFY(wide.save(widePath));
    const AvatarImageUtils::LoadResult tooWide =
        AvatarImageUtils::loadFromFile(widePath);
    QVERIFY(!tooWide.isValid());
    QVERIFY(tooWide.error.contains(QStringLiteral("12000")));
}

void AvatarEditorTest::editorCropsMovesAndZoomsWithinBounds()
{
    AvatarImageEditor editor;
    editor.resize(430, 430);
    editor.show();
    QCoreApplication::processEvents();

    QVERIFY(editor.setImage(makeSplitImage(800, 600)));
    QRectF crop = editor.cropRectInImage();
    QVERIFY(qAbs(crop.x() - 100.0) < 0.01);
    QVERIFY(qAbs(crop.y()) < 0.01);
    QVERIFY(qAbs(crop.width() - 600.0) < 0.01);
    QCOMPARE(crop.height(), crop.width());

    const QImage exported = editor.croppedImage(512);
    QCOMPARE(exported.size(), QSize(512, 512));

    // 从选区内部向右拖动到越界位置，选区应停靠在原图最右侧。
    const QRectF widgetCropBeforeDrag = editor.cropRectInImage();
    const QRectF imageRect = editor.displayedImageRect();
    const QPoint center(
        qRound(imageRect.left() + widgetCropBeforeDrag.center().x()
               * imageRect.width() / 800.0),
        qRound(imageRect.top() + widgetCropBeforeDrag.center().y()
               * imageRect.height() / 600.0));
    QTest::mousePress(&editor, Qt::LeftButton, Qt::NoModifier, center);
    QTest::mouseMove(&editor, center + QPoint(180, 0));
    QTest::mouseRelease(&editor, Qt::LeftButton, Qt::NoModifier,
                        center + QPoint(180, 0));
    crop = editor.cropRectInImage();
    QVERIFY(qAbs(crop.right() - 800.0) < 0.01);
    QVERIFY(crop.left() >= 0.0);
    QVERIFY(crop.top() >= 0.0);
    QVERIFY(crop.right() <= 800.0 + 0.01);
    QVERIFY(crop.bottom() <= 600.0 + 0.01);

    editor.resetCrop();
    const qreal fullSide = editor.cropRectInImage().width();
    QWheelEvent zoomIn(QPointF(215, 215), QPointF(215, 215),
                       QPoint(), QPoint(0, 120),
                       Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(&editor, &zoomIn);
    crop = editor.cropRectInImage();
    QVERIFY(crop.width() < fullSide);
    QVERIFY(qAbs(crop.width() - crop.height()) < 0.01);

    // 从右下角向中心拖动后，选区仍为正方形并满足最小尺寸。
    const QPoint bottomRight(
        qRound(imageRect.left() + crop.right() * imageRect.width() / 800.0),
        qRound(imageRect.top() + crop.bottom() * imageRect.height() / 600.0));
    QTest::mousePress(&editor, Qt::LeftButton, Qt::NoModifier, bottomRight);
    QTest::mouseMove(&editor, QPoint(100, 100));
    QTest::mouseRelease(&editor, Qt::LeftButton, Qt::NoModifier, QPoint(100, 100));
    crop = editor.cropRectInImage();
    QVERIFY(qAbs(crop.width() - crop.height()) < 0.01);
    QVERIFY(crop.width() >= editor.minimumCropSide() - 0.01);
    QVERIFY(crop.left() >= 0.0);
    QVERIFY(crop.top() >= 0.0);
    QVERIFY(crop.right() <= 800.0 + 0.01);
    QVERIFY(crop.bottom() <= 600.0 + 0.01);
}

void AvatarEditorTest::storeSavesAtomicallyAndFallsBack()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    AvatarStore store(directory.filePath(QStringLiteral("avatars")));

    const QImage source = makeSplitImage(300, 300);
    QString error;
    QVERIFY2(store.saveForUser(42, source, &error), qPrintable(error));
    QVERIFY(QFileInfo::exists(store.avatarPathForUser(42)));
    QVERIFY(store.hasValidCustomAvatar(42));

    QString resolvedPath;
    const QImage loaded = store.loadForUser(42, &resolvedPath);
    QCOMPARE(loaded.size(), QSize(512, 512));
    QCOMPARE(resolvedPath, store.avatarPathForUser(42));

    QFile savedFile(store.avatarPathForUser(42));
    QVERIFY(savedFile.open(QIODevice::ReadOnly));
    const QByteArray beforeFailure = savedFile.readAll();
    savedFile.close();

    QVERIFY(!store.saveForUser(42, QImage(), &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(savedFile.open(QIODevice::ReadOnly));
    QCOMPARE(savedFile.readAll(), beforeFailure);
    savedFile.close();

    QVERIFY(!store.saveForUser(0, source, &error));
    QVERIFY(!error.isEmpty());

    const QString corruptedPath = store.avatarPathForUser(99);
    QVERIFY(writeFile(corruptedPath, QByteArray("broken-avatar")));
    QString warning;
    QString fallbackPath;
    const QImage fallback = store.loadForUser(99, &fallbackPath, &warning);
    QVERIFY(!fallback.isNull());
    QVERIFY(!warning.isEmpty());
    QCOMPARE(fallbackPath, AvatarStore::defaultAvatarPath());
}

void AvatarEditorTest::dialogKeepsOpenWhenAcceptorFails()
{
    AvatarEditDialog dialog(makeSplitImage(640, 400));
    dialog.setOutputSize(512);
    int attempts = 0;
    dialog.setImageAcceptor([&attempts](const QImage &image, QString *error) {
        ++attempts;
        if (!image.isNull() && attempts == 1) {
            *error = QStringLiteral("模拟写入失败");
            return false;
        }
        return true;
    });
    dialog.show();
    QCoreApplication::processEvents();

    const QString previewPath = qEnvironmentVariable("AVATAR_PREVIEW_PATH");
    if (!previewPath.isEmpty()) {
        QVERIFY(dialog.grab().save(previewPath));
    }

    auto *saveButton = dialog.findChild<QPushButton *>(
        QStringLiteral("avatarPrimaryButton"));
    QVERIFY(saveButton);

    QSignalSpy acceptedSpy(&dialog, &QDialog::accepted);
    QTest::mouseClick(saveButton, Qt::LeftButton);
    QCOMPARE(attempts, 1);
    QCOMPARE(acceptedSpy.count(), 0);
    QVERIFY(dialog.acceptedImage().isNull());
    QVERIFY(dialog.isVisible());

    QTest::mouseClick(saveButton, Qt::LeftButton);
    QCOMPARE(attempts, 2);
    QCOMPARE(acceptedSpy.count(), 1);
    QCOMPARE(dialog.acceptedImage().size(), QSize(512, 512));
    QCOMPARE(dialog.result(), int(QDialog::Accepted));
}

QTEST_MAIN(AvatarEditorTest)

#include "avatar_editor_test.moc"
