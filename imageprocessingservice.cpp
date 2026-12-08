#include "imageprocessingservice.h"

#include <QTransform>

#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cmath>

// Isleme hatti (tek gecis):
//   ton (parlaklik/kontrast/sicaklik: tek LUT) -> doygunluk -> efekt (+yogunluk) -> keskinlik -> bulaniklik -> vinyet
// Efektlerin yaricaplari goruntunun uzun kenarina gore oranlanir; boylece kucuk on izleme ile
// tam cozunurlukte kaydedilen sonuc ayni gorunur.

namespace {
using Mode = ProcessingSettings::Mode;

// QImage verisini kopyalamadan cv::Mat olarak sarar. Donen Mat, image yasadigi surece gecerlidir.
cv::Mat wrap(const QImage &image)
{
    const int type = image.format() == QImage::Format_Grayscale8 ? CV_8UC1 : CV_8UC3;
    return cv::Mat(image.height(), image.width(), type,
                   const_cast<uchar *>(image.constBits()),
                   static_cast<size_t>(image.bytesPerLine()));
}

QImage toQImage(const cv::Mat &mat)
{
    const QImage::Format format = mat.channels() == 1 ? QImage::Format_Grayscale8 : QImage::Format_RGB888;
    return QImage(mat.data, mat.cols, mat.rows, static_cast<qsizetype>(mat.step), format).copy();
}

cv::Mat toGray(const cv::Mat &src)
{
    if (src.channels() == 1)
        return src;
    cv::Mat gray;
    cv::cvtColor(src, gray, cv::COLOR_RGB2GRAY);
    return gray;
}

cv::Mat toRgb(const cv::Mat &src)
{
    if (src.channels() == 3)
        return src;
    cv::Mat rgb;
    cv::cvtColor(src, rgb, cv::COLOR_GRAY2RGB);
    return rgb;
}

int longSide(const cv::Mat &m) { return std::max(m.cols, m.rows); }
int odd(int v) { return v | 1; }

cv::Mat posterizeLut(int levels)
{
    cv::Mat lut(1, 256, CV_8U);
    const double step = 255.0 / std::max(1, levels - 1);
    for (int i = 0; i < 256; ++i)
        lut.at<uchar>(i) = cv::saturate_cast<uchar>(std::round(std::round(i / step) * step));
    return lut;
}

// Parlaklik, kontrast ve sicaklik tek bir 3 kanalli tabloda birlesir: goruntu uzerinde tek gecis.
cv::Mat applyTone(const cv::Mat &in, const ProcessingSettings &s)
{
    if (s.brightness == 0 && s.contrast == 0 && s.warmth == 0)
        return in;

    const double alpha = 1.0 + s.contrast / 100.0;           // 0..2
    const double beta = s.brightness * 1.28;                  // -128..128
    const double warm = s.warmth * 0.35;                       // kirmiziya +, maviye -
    const double shift[3] = {warm, warm * 0.15, -warm};        // R, G, B

    cv::Mat lut(1, 256, CV_8UC3);
    for (int i = 0; i < 256; ++i) {
        const double v = (i - 128.0) * alpha + 128.0 + beta;
        auto &px = lut.at<cv::Vec3b>(i);
        for (int c = 0; c < 3; ++c)
            px[c] = cv::saturate_cast<uchar>(v + shift[c]);
    }
    cv::Mat out;
    cv::LUT(in, lut, out);
    return out;
}

cv::Mat applySaturation(const cv::Mat &in, int saturation)
{
    if (saturation == 0)
        return in;
    const double f = 1.0 + saturation / 100.0;  // 0 = gri, 2 = cift doygunluk
    cv::Mat gray3 = toRgb(toGray(in));
    cv::Mat out;
    cv::addWeighted(in, f, gray3, 1.0 - f, 0.0, out);
    return out;
}

cv::Mat effectCartoon(const cv::Mat &rgb, int colors)
{
    // Renkler: kucuk kopyada kenar koruyan yumusatma (hizli), sonra buyutme ve renk sadelestirme.
    cv::Mat small = rgb;
    for (int i = 0; i < 3 && longSide(small) > 500; ++i)
        cv::pyrDown(small, small);
    cv::Mat tmp;
    for (int i = 0; i < 3; ++i) {
        cv::bilateralFilter(small, tmp, 7, 40, 7);
        cv::bilateralFilter(tmp, small, 7, 40, 7);
    }
    cv::Mat color;
    cv::resize(small, color, rgb.size(), 0, 0, cv::INTER_LINEAR);
    cv::LUT(color, posterizeLut(colors), color);

    // Cizgiler yumusatilmis kucuk kopyadan cikarilir: doku/gurultu benek olusturmaz, kalinlik
    // on izleme ve kayitta ayni kalir. Dogrusal buyutme cizgilere yumusak kenar verir.
    cv::Mat gray = toGray(small);
    cv::medianBlur(gray, gray, 5);
    cv::Mat edges;
    cv::adaptiveThreshold(gray, edges, 255, cv::ADAPTIVE_THRESH_MEAN_C, cv::THRESH_BINARY, 9, 5);
    cv::resize(edges, edges, rgb.size(), 0, 0, cv::INTER_LINEAR);
    const double upscale = double(longSide(rgb)) / longSide(small);
    if (upscale > 1.5)
        cv::GaussianBlur(edges, edges, cv::Size(), upscale * 0.45); // basamaklanmayi giderir

    cv::Mat out;
    cv::multiply(color, toRgb(edges), out, 1.0 / 255.0);
    return out;
}

cv::Mat effectSketch(const cv::Mat &rgb, int softness)
{
    // Karakalem: gri goruntu, bulaniklastirilmis negatifine "renk sovma" ile bolunur.
    cv::Mat gray = toGray(rgb);
    cv::Mat blurred;
    cv::GaussianBlur(255 - gray, blurred, cv::Size(), std::max(0.5, softness * longSide(rgb) / 1500.0));
    cv::Mat out;
    cv::divide(gray, 255 - blurred, out, 256.0);
    return out;
}

cv::Mat effectEdges(const cv::Mat &rgb, int sensitivity)
{
    cv::Mat gray = toGray(rgb);
    cv::GaussianBlur(gray, gray, cv::Size(), 0.6 + longSide(rgb) / 1600.0);
    const double high = 20.0 + (100 - sensitivity) * 2.3;  // hassasiyet arttikca esik duser
    cv::Mat edges;
    cv::Canny(gray, edges, high * 0.5, high);

    // Buyuk goruntulerde cizgi kalinligi on izlemeyle ayni kalsin.
    const int thickness = longSide(rgb) / 1400;
    if (thickness >= 2)
        cv::dilate(edges, edges, cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(thickness, thickness)));
    return edges;
}

cv::Mat effectEmboss(const cv::Mat &rgb)
{
    // Kabartma: goruntunun kaydirilmis iki kopyasinin farki (buyuk cekirdek gerektirmez).
    const cv::Mat gray = toGray(rgb);
    const int d = std::max(1, longSide(rgb) / 600);
    cv::Mat padded;
    cv::copyMakeBorder(gray, padded, d, d, d, d, cv::BORDER_REPLICATE);
    const cv::Mat a = padded(cv::Rect(2 * d, 2 * d, gray.cols, gray.rows));
    const cv::Mat b = padded(cv::Rect(0, 0, gray.cols, gray.rows));
    cv::Mat out;
    cv::addWeighted(a, 1.5, b, -1.5, 128.0, out, CV_8U);
    return out;
}

cv::Mat applyEffect(const cv::Mat &rgb, Mode mode, int param)
{
    cv::Mat out;
    switch (mode) {
    case Mode::Original:
        return rgb;
    case Mode::BlackWhite:
        return toGray(rgb);
    case Mode::Sepia: {
        const cv::Matx33f m(0.393f, 0.769f, 0.189f,
                            0.349f, 0.686f, 0.168f,
                            0.272f, 0.534f, 0.131f);
        cv::transform(rgb, out, m);
        return out;
    }
    case Mode::Cartoon:
        return effectCartoon(rgb, param);
    case Mode::Sketch:
        return effectSketch(rgb, param);
    case Mode::Thermal:
        cv::applyColorMap(toGray(rgb), out, cv::COLORMAP_INFERNO);
        cv::cvtColor(out, out, cv::COLOR_BGR2RGB);
        return out;
    case Mode::Posterize:
        cv::LUT(rgb, posterizeLut(param), out);
        return out;
    case Mode::Pixelate: {
        const int block = std::max(2, static_cast<int>(std::lround(param * longSide(rgb) / 400.0)));
        cv::Mat small;
        cv::resize(rgb, small, cv::Size(std::max(1, rgb.cols / block), std::max(1, rgb.rows / block)), 0, 0, cv::INTER_AREA);
        cv::resize(small, out, rgb.size(), 0, 0, cv::INTER_NEAREST);
        return out;
    }
    case Mode::Edges:
        return effectEdges(rgb, param);
    case Mode::Emboss:
        return effectEmboss(rgb);
    case Mode::Threshold:
        cv::threshold(toGray(rgb), out, param, 255, cv::THRESH_BINARY);
        return out;
    case Mode::Negative:
        cv::bitwise_not(rgb, out);
        return out;
    }
    return rgb;
}

cv::Mat applyVignette(const cv::Mat &in, int strength)
{
    // Maske kucuk boyutta hesaplanip buyutulur: tam cozunurlukte piksel basina karekok/uslu islem yok.
    const int mw = 256;
    const int mh = std::max(1, static_cast<int>(std::lround(256.0 * in.rows / in.cols)));
    cv::Mat mask(mh, mw, CV_8U);
    const double k = strength / 100.0 * 0.85;
    for (int y = 0; y < mh; ++y) {
        const double dy = (y + 0.5) / mh * 2.0 - 1.0;
        auto *row = mask.ptr<uchar>(y);
        for (int x = 0; x < mw; ++x) {
            const double dx = (x + 0.5) / mw * 2.0 - 1.0;
            const double r = std::sqrt(dx * dx + dy * dy) / std::sqrt(2.0);
            const double t = std::clamp((r - 0.3) / 0.7, 0.0, 1.0);
            row[x] = cv::saturate_cast<uchar>(255.0 * (1.0 - k * t * t * (3.0 - 2.0 * t)));
        }
    }
    cv::resize(mask, mask, in.size(), 0, 0, cv::INTER_LINEAR);
    if (in.channels() == 3)
        mask = toRgb(mask);
    cv::Mat out;
    cv::multiply(in, mask, out, 1.0 / 255.0);
    return out;
}
} // namespace

QStringList ProcessingSettings::describe() const
{
    QStringList ops;
    if (mode != Mode::Original) {
        QString text = tr(effect().name);
        if (effect().paramName)
            text += QStringLiteral(" (%1)").arg(param());
        if (amount < 100)
            text += QStringLiteral(" %1%").arg(amount);
        ops << text;
    }
    if (brightness) ops << tr("Brightness (%1)").arg(brightness);
    if (contrast)   ops << tr("Contrast (%1)").arg(contrast);
    if (saturation) ops << tr("Saturation (%1)").arg(saturation);
    if (warmth)     ops << tr("Warmth (%1)").arg(warmth);
    if (sharpness)  ops << tr("Sharpness (%1)").arg(sharpness);
    if (blur)       ops << tr("Blur (%1)").arg(blur);
    if (vignette)   ops << tr("Vignette (%1)").arg(vignette);
    return ops;
}

bool ImageGeometry::isIdentity() const
{
    return rotation == 0 && !flipH && !flipV && crop == QRectF(0.0, 0.0, 1.0, 1.0);
}

void ImageGeometry::rotate(bool clockwise)
{
    // Tek eksende cevrilmis goruntude dondurme yonu tersine doner.
    int step = clockwise ? 90 : -90;
    if (flipH != flipV)
        step = -step;
    rotation = (rotation + step + 360) % 360;

    crop = clockwise ? QRectF(1.0 - crop.bottom(), crop.left(), crop.height(), crop.width())
                     : QRectF(crop.top(), 1.0 - crop.right(), crop.height(), crop.width());
}

void ImageGeometry::flip(Qt::Orientation orientation)
{
    if (orientation == Qt::Horizontal) {
        flipH = !flipH;
        crop.moveLeft(1.0 - crop.right());
    } else {
        flipV = !flipV;
        crop.moveTop(1.0 - crop.bottom());
    }
}

void ImageGeometry::applyCrop(const QRectF &s)
{
    crop = QRectF(crop.x() + s.x() * crop.width(), crop.y() + s.y() * crop.height(),
                  s.width() * crop.width(), s.height() * crop.height());
}

QImage ImageGeometry::apply(const QImage &image) const
{
    if (image.isNull() || isIdentity())
        return image; // kopya yok

    QImage out = image;
    if (rotation != 0)
        out = out.transformed(QTransform().rotate(rotation)); // 90'in katlari: kayipsiz, hizli yol
    if (flipH || flipV)
        out = out.flipped((flipH ? Qt::Horizontal : Qt::Orientations()) | (flipV ? Qt::Vertical : Qt::Orientations()));
    if (crop != QRectF(0.0, 0.0, 1.0, 1.0)) {
        const QRect area = QRectF(crop.x() * out.width(), crop.y() * out.height(),
                                  crop.width() * out.width(), crop.height() * out.height())
                               .toRect()
                               .intersected(out.rect());
        if (!area.isEmpty())
            out = out.copy(area);
    }
    return out;
}

QStringList ImageGeometry::describe() const
{
    QStringList ops;
    if (rotation != 0) ops << tr("Rotate %1°").arg(rotation);
    if (flipH)         ops << tr("Flip horizontal");
    if (flipV)         ops << tr("Flip vertical");
    if (crop != QRectF(0.0, 0.0, 1.0, 1.0)) ops << tr("Crop");
    return ops;
}

QImage ImageProcessingService::normalize(const QImage &image)
{
    if (image.format() == QImage::Format_RGB888)
        return image;
    return image.convertToFormat(QImage::Format_RGB888);
}

QImage ImageProcessingService::process(const QImage &source, const ProcessingSettings &s, double scale)
{
    if (source.isNull())
        return {};

    const cv::Mat input = wrap(source);
    cv::Mat out = applySaturation(applyTone(input, s), s.saturation);

    if (s.mode != Mode::Original) {
        const cv::Mat toned = out;
        cv::Mat effect = applyEffect(toned, s.mode, s.param());
        if (s.amount < 100) {
            // Yogunluk: efekt sonucu, tonlanmis goruntuyle karistirilir.
            const double a = s.amount / 100.0;
            cv::addWeighted(toRgb(effect), a, toned, 1.0 - a, 0.0, effect);
        }
        out = effect;
    }

    if (s.sharpness > 0) {
        cv::Mat blurred, sharpened;
        cv::GaussianBlur(out, blurred, cv::Size(), std::max(0.6, 2.0 * scale));
        const double a = s.sharpness / 50.0;
        cv::addWeighted(out, 1.0 + a, blurred, -a, 0.0, sharpened);
        out = sharpened;
    }

    if (s.blur > 0) {
        const double sigma = s.blur * 0.4 * scale;
        if (sigma >= 0.3) {
            cv::Mat blurred;
            cv::GaussianBlur(out, blurred, cv::Size(), sigma);
            out = blurred;
        }
    }

    if (s.vignette > 0)
        out = applyVignette(out, s.vignette);

    // Hicbir islem yapilmadiysa kopya olusturmadan kaynagi dondur.
    if (out.data == input.data)
        return source;
    return toQImage(out);
}

HistogramData ImageProcessingService::histogram(const QImage &image)
{
    HistogramData data;
    if (image.isNull() || (image.format() != QImage::Format_RGB888 && image.format() != QImage::Format_Grayscale8))
        return data;

    const cv::Mat mat = wrap(image);
    const int bins = 256;
    const float range[] = {0.f, 256.f};
    const float *ranges = range;
    const auto fill = [&](const cv::Mat &src, int channel, std::array<float, 256> &target) {
        cv::Mat hist;
        cv::calcHist(&src, 1, &channel, cv::Mat(), hist, 1, &bins, &ranges);
        std::copy_n(hist.ptr<float>(), 256, target.begin());
    };

    data.grayscale = mat.channels() == 1;
    if (data.grayscale) {
        fill(mat, 0, data.bins[3]);
        data.bins[0] = data.bins[1] = data.bins[2] = data.bins[3];
    } else {
        for (int c = 0; c < 3; ++c)
            fill(mat, c, data.bins[c]);
        fill(toGray(mat), 0, data.bins[3]);
    }

    const auto &luma = data.bins[3];
    double sum = 0;
    for (int i = 0; i < 256; ++i) {
        data.total += luma[i];
        sum += double(i) * luma[i];
    }
    if (data.total > 0) {
        data.mean = sum / data.total;
        data.shadows = (luma[0] + luma[1] + luma[2]) / data.total * 100.0;
        data.highlights = (luma[253] + luma[254] + luma[255]) / data.total * 100.0;
    }
    return data;
}

int ImageProcessingService::autoThreshold(const QImage &image)
{
    if (image.isNull())
        return kEffects[static_cast<size_t>(ProcessingSettings::Mode::Threshold)].def;
    cv::Mat dst;
    return static_cast<int>(cv::threshold(toGray(wrap(normalize(image))), dst, 0, 255,
                                          cv::THRESH_BINARY | cv::THRESH_OTSU));
}
