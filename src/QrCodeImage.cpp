#include "QrCodeImage.h"

#include "qrcodegen.hpp"

#include <QImage>
#include <QPainter>
#include <stdexcept>

QPixmap renderQrCode(const QString &text)
{
    if (text.isEmpty())
        return {};

    try {
        const qrcodegen::QrCode code =
            qrcodegen::QrCode::encodeText(text.toUtf8().constData(),
                                          qrcodegen::QrCode::Ecc::MEDIUM);
        constexpr int border = 4;
        constexpr int scale = 6;
        const int modules = code.getSize();
        const int pixels = (modules + border * 2) * scale;

        QImage image(pixels, pixels, QImage::Format_RGB32);
        image.fill(Qt::white);

        QPainter painter(&image);
        painter.setPen(Qt::NoPen);
        painter.setBrush(Qt::black);
        for (int y = 0; y < modules; ++y) {
            for (int x = 0; x < modules; ++x) {
                if (code.getModule(x, y)) {
                    painter.drawRect((x + border) * scale, (y + border) * scale, scale,
                                     scale);
                }
            }
        }
        painter.end();
        return QPixmap::fromImage(image);
    } catch (const std::exception &) {
        return {};
    }
}
