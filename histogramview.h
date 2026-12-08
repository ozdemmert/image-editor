#ifndef HISTOGRAMVIEW_H
#define HISTOGRAMVIEW_H

#include "imageprocessingservice.h"

#include <QWidget>

// Ekrandaki goruntunun histogrami: RGB kanallari ya da parlaklik, eksen ve ozet bilgilerle.
// Fare ile uzerine gelince o parlaklik degerindeki piksel orani gosterilir.
class HistogramView : public QWidget
{
    Q_DECLARE_TR_FUNCTIONS(HistogramView)

public:
    enum class Channels { Rgb, Luminance };

    explicit HistogramView(QWidget *parent = nullptr);

    void setData(const HistogramData &data);
    void clear();
    void setChannels(Channels channels);
    Channels channels() const { return m_channels; }

    QSize sizeHint() const override { return {240, 150}; }

protected:
    void paintEvent(QPaintEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    QRectF plotRect() const;

    HistogramData m_data;
    bool m_valid = false;
    Channels m_channels = Channels::Rgb;
    int m_hover = -1;
};

#endif
