#ifndef IMAGEPROCESSINGSERVICE_H
#define IMAGEPROCESSINGSERVICE_H

#include <QCoreApplication>
#include <QImage>
#include <QRectF>
#include <QStringList>

#include <array>

// Efekt tablosu: ad, (varsa) tek ayarinin adi ve araligi. Arayuz bu tablodan kurulur.
struct EffectInfo
{
    const char *name;
    const char *paramName; // nullptr: ayari yok
    int min;
    int max;
    int def;
};

inline constexpr std::array<EffectInfo, 12> kEffects = {{
    {QT_TRANSLATE_NOOP("ImageProcessing", "Original"), nullptr, 0, 0, 0},
    {QT_TRANSLATE_NOOP("ImageProcessing", "Black & white"), nullptr, 0, 0, 0},
    {QT_TRANSLATE_NOOP("ImageProcessing", "Sepia"), nullptr, 0, 0, 0},
    {QT_TRANSLATE_NOOP("ImageProcessing", "Cartoon"), QT_TRANSLATE_NOOP("ImageProcessing", "Colors"), 2, 16, 6},
    {QT_TRANSLATE_NOOP("ImageProcessing", "Pencil sketch"), QT_TRANSLATE_NOOP("ImageProcessing", "Softness"), 1, 50, 20},
    {QT_TRANSLATE_NOOP("ImageProcessing", "Thermal"), nullptr, 0, 0, 0},
    {QT_TRANSLATE_NOOP("ImageProcessing", "Posterize"), QT_TRANSLATE_NOOP("ImageProcessing", "Levels"), 2, 16, 4},
    {QT_TRANSLATE_NOOP("ImageProcessing", "Pixelate"), QT_TRANSLATE_NOOP("ImageProcessing", "Block size"), 1, 40, 8},
    {QT_TRANSLATE_NOOP("ImageProcessing", "Edges"), QT_TRANSLATE_NOOP("ImageProcessing", "Sensitivity"), 0, 100, 50},
    {QT_TRANSLATE_NOOP("ImageProcessing", "Emboss"), nullptr, 0, 0, 0},
    {QT_TRANSLATE_NOOP("ImageProcessing", "Threshold"), QT_TRANSLATE_NOOP("ImageProcessing", "Threshold"), 0, 255, 128},
    {QT_TRANSLATE_NOOP("ImageProcessing", "Negative"), nullptr, 0, 0, 0},
}};

// Tum duzenleme ayarlari tek yerde; arayuz bu yapiyi doldurur, servis tek geciste uygular.
struct ProcessingSettings
{
    Q_DECLARE_TR_FUNCTIONS(ImageProcessing)
public:
    // Sira kEffects ile ayni olmali.
    enum class Mode { Original, BlackWhite, Sepia, Cartoon, Sketch, Thermal, Posterize, Pixelate, Edges, Emboss, Threshold, Negative };

    static constexpr std::array<int, kEffects.size()> defaultParams()
    {
        std::array<int, kEffects.size()> params{};
        for (size_t i = 0; i < kEffects.size(); ++i)
            params[i] = kEffects[i].def;
        return params;
    }

    Mode mode = Mode::Original;
    std::array<int, kEffects.size()> params = defaultParams(); // her efektin kendi degeri korunur
    int amount = 100;          // efekt yogunlugu, %

    // Ayarlar: 0 = degisiklik yok
    int brightness = 0;        // -100..100
    int contrast = 0;          // -100..100
    int saturation = 0;        // -100..100
    int warmth = 0;            // -100..100
    int sharpness = 0;         // 0..100
    int blur = 0;              // 0..50
    int vignette = 0;          // 0..100

    int param() const { return params[static_cast<size_t>(mode)]; }
    const EffectInfo &effect() const { return kEffects[static_cast<size_t>(mode)]; }
    QStringList describe() const;
    bool operator==(const ProcessingSettings &) const = default;
};

// Dondurme, cevirme ve kirpma. Sira: dondur -> cevir -> kirp.
// Kirpma alani, dondurulmus/cevrilmis goruntuye gore 0..1 araliginda tutulur;
// boylece sonraki dondurme/cevirmelerde kayipsiz donusturulebilir.
struct ImageGeometry
{
    Q_DECLARE_TR_FUNCTIONS(ImageProcessing)
public:
    int rotation = 0;          // saat yonunde: 0, 90, 180, 270
    bool flipH = false;
    bool flipV = false;
    QRectF crop{0.0, 0.0, 1.0, 1.0};

    bool isIdentity() const;
    void rotate(bool clockwise);
    void flip(Qt::Orientation orientation);
    void applyCrop(const QRectF &selection); // selection: ekrandaki (kirpilmis) goruntuye gore 0..1
    QImage apply(const QImage &image) const;
    QStringList describe() const;
    bool operator==(const ImageGeometry &) const = default;
};

// Histogram verisi: kanal basina 256 kutu (R, G, B, parlaklik) ve ozet degerler.
struct HistogramData
{
    std::array<std::array<float, 256>, 4> bins{};
    double total = 0;
    double mean = 0;        // ortalama parlaklik, 0..255
    double shadows = 0;     // tamamen koyu piksel orani, %
    double highlights = 0;  // tamamen parlak piksel orani, %
    bool grayscale = false;
};

class ImageProcessingService
{
public:
    // Kaynak goruntuyu (RGB888) ayarlara gore isler.
    // scale: on izleme icin kucultulmus goruntulerde piksel tabanli yaricaplari oranlar.
    static QImage process(const QImage &source, const ProcessingSettings &settings, double scale = 1.0);

    // Isleme hattinin bekledigi formata (RGB888) cevirir.
    static QImage normalize(const QImage &image);

    static HistogramData histogram(const QImage &image);

    // Esikleme icin otomatik deger (Otsu yontemi).
    static int autoThreshold(const QImage &image);
};

#endif
