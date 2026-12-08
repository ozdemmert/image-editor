#ifndef IMAGEVIEW_H
#define IMAGEVIEW_H

#include <QImage>
#include <QRectF>
#include <QWidget>

// Goruntuyu oranini koruyarak ortalayip cizen hafif tuval.
// Kirpma modunda fareyle alan secilir; secim goruntuye gore 0..1 araliginda tutulur.
class ImageView : public QWidget
{
public:
    explicit ImageView(QWidget *parent = nullptr);

    void setImage(const QImage &image);
    void clear();
    void setPlaceholder(const QString &text);
    void setBadge(const QString &text);

    void setCropMode(bool on);
    bool cropMode() const { return m_cropMode; }
    QRectF cropSelection() const; // gecersizse bos

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    QRect imageRect() const;
    QPointF toImage(const QPointF &pos) const;

    QImage m_image;
    QString m_placeholder;
    QString m_badge;
    bool m_cropMode = false;
    bool m_dragging = false;
    QPointF m_anchor;   // 0..1
    QPointF m_current;  // 0..1
};

#endif
