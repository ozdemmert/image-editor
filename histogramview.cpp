#include "histogramview.h"

#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>

namespace {
const QColor kPlotBg(0xF1, 0xF0, 0xE8);
const QColor kGrid(0xE5, 0xE1, 0xDA);
const QColor kBorder(0xB3, 0xC8, 0xCF);
const QColor kText(0x5E, 0x7C, 0x86);
const QColor kLuma(0x89, 0xA8, 0xB2);
const QColor kChannel[3] = {QColor(196, 92, 88), QColor(96, 156, 106), QColor(84, 122, 186)};
constexpr int kAxisHeight = 16;
constexpr int kStatsHeight = 18;
} // namespace

HistogramView::HistogramView(QWidget *parent)
    : QWidget(parent)
{
    setMouseTracking(true);
    setMinimumHeight(140);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void HistogramView::setData(const HistogramData &data)
{
    m_data = data;
    m_valid = data.total > 0;
    update();
}

void HistogramView::clear()
{
    m_valid = false;
    m_hover = -1;
    update();
}

void HistogramView::setChannels(Channels channels)
{
    m_channels = channels;
    update();
}

QRectF HistogramView::plotRect() const
{
    return QRectF(0.5, 0.5, width() - 1.0, height() - kAxisHeight - kStatsHeight - 1.0);
}

void HistogramView::mouseMoveEvent(QMouseEvent *event)
{
    const QRectF plot = plotRect();
    const int value = plot.contains(event->position())
                          ? std::clamp(int((event->position().x() - plot.left()) / plot.width() * 256.0), 0, 255)
                          : -1;
    if (value != m_hover) {
        m_hover = value;
        update();
    }
}

void HistogramView::leaveEvent(QEvent *)
{
    m_hover = -1;
    update();
}

void HistogramView::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF plot = plotRect();

    // Zemin ve izgara (ceyrek tonlar)
    p.setPen(QPen(kBorder, 1));
    p.setBrush(kPlotBg);
    p.drawRect(plot);
    p.setPen(QPen(kGrid, 1));
    for (int i = 1; i < 4; ++i) {
        const double x = plot.left() + plot.width() * i / 4.0;
        p.drawLine(QPointF(x, plot.top() + 1), QPointF(x, plot.bottom() - 1));
    }

    // Eksen etiketleri
    QFont small = font();
    small.setPointSizeF(font().pointSizeF() * 0.8);
    p.setFont(small);
    p.setPen(kText);
    const QRectF axis(plot.left(), plot.bottom() + 2, plot.width(), kAxisHeight - 2);
    p.drawText(axis, Qt::AlignLeft | Qt::AlignTop, QStringLiteral("0"));
    p.drawText(axis, Qt::AlignHCenter | Qt::AlignTop, QStringLiteral("128"));
    p.drawText(axis, Qt::AlignRight | Qt::AlignTop, QStringLiteral("255"));

    const QRectF stats(0, height() - kStatsHeight, width(), kStatsHeight);
    if (!m_valid) {
        p.drawText(plot, Qt::AlignCenter, tr("No image"));
        return;
    }

    // Olcek: karekok (kucuk degerler de gorunur) ve uc kutular haric en buyuk deger
    // (tamamen siyah/beyaz alanlar grafigi ezmesin).
    const bool rgb = m_channels == Channels::Rgb && !m_data.grayscale;
    float peak = 1.f;
    for (int c = rgb ? 0 : 3; c < (rgb ? 3 : 4); ++c)
        peak = std::max(peak, *std::max_element(m_data.bins[c].begin() + 1, m_data.bins[c].end() - 1));
    const double norm = std::sqrt(double(peak));

    const QRectF area = plot.adjusted(1, 4, -1, -1);
    const auto curve = [&](const std::array<float, 256> &bins) {
        QPainterPath path(QPointF(area.left(), area.bottom()));
        for (int i = 0; i < 256; ++i) {
            const double h = std::min(1.0, std::sqrt(double(bins[i])) / norm);
            path.lineTo(area.left() + area.width() * (i + 0.5) / 256.0, area.bottom() - h * area.height());
        }
        path.lineTo(area.right(), area.bottom());
        path.closeSubpath();
        return path;
    };

    if (rgb) {
        for (int c = 0; c < 3; ++c) {
            QColor fillColor = kChannel[c];
            fillColor.setAlpha(70);
            p.setBrush(fillColor);
            p.setPen(QPen(kChannel[c], 1.2));
            p.drawPath(curve(m_data.bins[c]));
        }
    } else {
        QColor fillColor = kLuma;
        fillColor.setAlpha(150);
        p.setBrush(fillColor);
        p.setPen(QPen(kLuma.darker(140), 1.2));
        p.drawPath(curve(m_data.bins[3]));
    }

    // Uzerine gelinen deger
    if (m_hover >= 0) {
        const double x = area.left() + area.width() * (m_hover + 0.5) / 256.0;
        p.setPen(QPen(QColor(0x2E, 0x3A, 0x3E), 1, Qt::DashLine));
        p.drawLine(QPointF(x, plot.top() + 1), QPointF(x, plot.bottom() - 1));
    }

    // Ozet satiri
    const QLocale locale;
    QString text;
    if (m_hover >= 0) {
        const double share = m_data.bins[3][m_hover] / m_data.total * 100.0;
        text = tr("Value %1: %2% of pixels").arg(m_hover).arg(locale.toString(share, 'f', 2));
    } else {
        text = tr("Mean %1 · Shadows %2% · Highlights %3%")
                   .arg(qRound(m_data.mean))
                   .arg(locale.toString(m_data.shadows, 'f', 1), locale.toString(m_data.highlights, 'f', 1));
    }
    p.setPen(kText);
    p.drawText(stats, Qt::AlignLeft | Qt::AlignVCenter, text);
}
