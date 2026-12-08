#include "imageview.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>

namespace {
const QColor kShade(46, 58, 62, 140);
const QColor kAccent(0x89, 0xA8, 0xB2);
const QColor kLight(0xF1, 0xF0, 0xE8);
constexpr double kMinSelection = 0.01;
} // namespace

ImageView::ImageView(QWidget *parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_StyledBackground, true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setMinimumSize(200, 160);
}

void ImageView::setImage(const QImage &image)
{
    m_image = image;
    update();
}

void ImageView::clear()
{
    m_image = QImage();
    setCropMode(false);
    update();
}

void ImageView::setPlaceholder(const QString &text)
{
    m_placeholder = text;
    update();
}

void ImageView::setBadge(const QString &text)
{
    if (m_badge == text)
        return;
    m_badge = text;
    update();
}

void ImageView::setCropMode(bool on)
{
    m_cropMode = on;
    m_dragging = false;
    m_anchor = m_current = QPointF();
    setCursor(on ? Qt::CrossCursor : Qt::ArrowCursor);
    update();
}

QRectF ImageView::cropSelection() const
{
    const QRectF r = QRectF(m_anchor, m_current).normalized();
    if (r.width() < kMinSelection || r.height() < kMinSelection)
        return {};
    return r;
}

QRect ImageView::imageRect() const
{
    if (m_image.isNull())
        return {};
    const QRect area = rect().adjusted(16, 16, -16, -16);
    const QSize size = m_image.size().scaled(area.size(), Qt::KeepAspectRatio);
    return QRect(area.x() + (area.width() - size.width()) / 2,
                 area.y() + (area.height() - size.height()) / 2,
                 size.width(), size.height());
}

QPointF ImageView::toImage(const QPointF &pos) const
{
    const QRect r = imageRect();
    if (r.isEmpty())
        return {};
    return QPointF(std::clamp((pos.x() - r.x()) / r.width(), 0.0, 1.0),
                   std::clamp((pos.y() - r.y()) / r.height(), 0.0, 1.0));
}

void ImageView::mousePressEvent(QMouseEvent *event)
{
    if (!m_cropMode || event->button() != Qt::LeftButton || m_image.isNull())
        return QWidget::mousePressEvent(event);
    m_dragging = true;
    m_anchor = m_current = toImage(event->position());
    update();
}

void ImageView::mouseMoveEvent(QMouseEvent *event)
{
    if (!m_dragging)
        return QWidget::mouseMoveEvent(event);
    m_current = toImage(event->position());
    update();
}

void ImageView::mouseReleaseEvent(QMouseEvent *event)
{
    if (!m_dragging)
        return QWidget::mouseReleaseEvent(event);
    m_dragging = false;
    m_current = toImage(event->position());
    update();
}

void ImageView::paintEvent(QPaintEvent *)
{
    QPainter painter(this);

    if (m_image.isNull()) {
        painter.setPen(palette().color(QPalette::PlaceholderText));
        painter.drawText(rect().adjusted(16, 16, -16, -16), Qt::AlignCenter | Qt::TextWordWrap, m_placeholder);
        return;
    }

    // On izleme zaten ekran boyutunda hazirlandigi icin buradaki olcekleme ucuzdur.
    const QRect target = imageRect();
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.drawImage(target, m_image);

    if (m_cropMode) {
        const QRectF sel = QRectF(m_anchor, m_current).normalized();
        if (!sel.isEmpty()) {
            const QRectF area(target.x() + sel.x() * target.width(), target.y() + sel.y() * target.height(),
                              sel.width() * target.width(), sel.height() * target.height());
            QPainterPath outside;
            outside.addRect(target);
            outside.addRect(area);
            painter.fillPath(outside, kShade);
            painter.setPen(QPen(kLight, 1));
            painter.drawRect(area.adjusted(0, 0, -1, -1));
            painter.setPen(QPen(kAccent, 1, Qt::DashLine));
            painter.drawRect(area.adjusted(0, 0, -1, -1));
        } else {
            painter.fillRect(target, QColor(46, 58, 62, 60));
        }
    }

    if (!m_badge.isEmpty()) {
        const QFontMetrics fm = painter.fontMetrics();
        const QRect badge(target.x() + 10, target.y() + 10,
                          fm.horizontalAdvance(m_badge) + 16, fm.height() + 8);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(kLight);
        painter.drawRoundedRect(badge, 3, 3);
        painter.setPen(QColor(0x2E, 0x3A, 0x3E));
        painter.drawText(badge, Qt::AlignCenter, m_badge);
    }
}
