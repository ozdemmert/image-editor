#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include "imageprocessingservice.h"

#include <QImage>
#include <QMainWindow>
#include <QTimer>
#include <QVector>

class AppDatabase;
class HistogramView;
class ImageView;
class QAction;
class QActionGroup;
class QGridLayout;
class QLabel;
class QListWidget;
class QMenu;
class QSlider;
class QSpinBox;
class QToolButton;
class QVBoxLayout;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(AppDatabase &db, QWidget *parent = nullptr);
    void openFile(const QString &path) { loadImage(path); }

protected:
    void closeEvent(QCloseEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    // Geri al / yinele icin bir duzenleme anlik goruntusu
    struct EditState
    {
        ProcessingSettings filters;
        ImageGeometry geometry;
        bool operator==(const EditState &) const = default;
    };

    // Etiket + elle yazilabilen sayi kutusu + kaydirici
    struct SliderControl
    {
        QWidget *row = nullptr;
        QLabel *label = nullptr;
        QSlider *slider = nullptr;
        QSpinBox *spin = nullptr;
        QGridLayout *grid = nullptr;
        int value() const;
        void setValue(int v) const;
        void setRange(int min, int max, int def) const;
    };

    // Kurulum
    void createActions();
    void createMenus();
    QWidget *buildTopBar();
    QWidget *buildSidePanel();
    QWidget *buildEffectStrip();
    SliderControl addSlider(QVBoxLayout *layout, const QString &text, int min, int max, int def);

    // Dosya
    void openImage();
    void loadImage(const QString &fileName);
    void closeImage();
    void saveImage();
    void openHistory();
    void updateRecentMenu();

    // Duzenleme durumu
    ProcessingSettings::Mode currentMode() const;
    EditState currentState() const;
    void applyState(const EditState &state);
    void onControlChanged();
    void commitState();
    void flushPendingCommit();
    void undo();
    void redo();
    void resetAll();
    void updateActions();
    void updateEffectControls();
    void applyAutoThreshold();

    // Geometri
    void rotate(bool clockwise);
    void flip(Qt::Orientation orientation);
    void setCropMode(bool on);
    void finishCrop(bool apply);
    void setImageGeometry(const ImageGeometry &geometry);

    // On izleme
    void refreshControls();
    void scheduleUpdate();
    void rebuildBase();
    void rebuildPreview();
    void rebuildThumbnails();
    void renderPreview();
    void setComparing(bool on);

    void setLanguage(const QString &code);

    AppDatabase &m_db;

    // Eylemler
    QAction *m_openAction = nullptr;
    QAction *m_saveAction = nullptr;
    QAction *m_closeAction = nullptr;
    QAction *m_undoAction = nullptr;
    QAction *m_redoAction = nullptr;
    QAction *m_resetAction = nullptr;
    QAction *m_rotateLeftAction = nullptr;
    QAction *m_rotateRightAction = nullptr;
    QAction *m_flipHAction = nullptr;
    QAction *m_flipVAction = nullptr;
    QAction *m_cropAction = nullptr;
    QAction *m_applyCropAction = nullptr;
    QAction *m_cancelCropAction = nullptr;
    QAction *m_historyAction = nullptr;
    QActionGroup *m_languageGroup = nullptr;
    QMenu *m_recentMenu = nullptr;

    // Arayuz
    ImageView *m_view = nullptr;
    QListWidget *m_effectStrip = nullptr;
    HistogramView *m_histogram = nullptr;
    QToolButton *m_compareButton = nullptr;
    QWidget *m_sidePanel = nullptr;
    QLabel *m_effectName = nullptr;
    QLabel *m_effectHint = nullptr;
    QToolButton *m_autoThresholdButton = nullptr;
    SliderControl m_param;
    SliderControl m_amount;
    SliderControl m_brightness;
    SliderControl m_contrast;
    SliderControl m_saturation;
    SliderControl m_warmth;
    SliderControl m_sharpness;
    SliderControl m_blur;
    SliderControl m_vignette;
    SliderControl m_quality;
    QLabel *m_infoLabel = nullptr;

    // Goruntu verisi
    QImage m_source;          // dosyadan okunan, tam cozunurluk
    QImage m_base;            // geometri uygulanmis tam cozunurluk (kayit icin)
    QImage m_preview;         // m_base'in ekran boyutuna kucultulmus hali
    double m_previewScale = 1.0;
    QString m_sourcePath;
    ImageGeometry m_geometry;
    std::array<int, kEffects.size()> m_params = ProcessingSettings::defaultParams();
    bool m_comparing = false;
    bool m_cancelCrop = false;

    // Gecmis yigini
    QVector<EditState> m_states;
    int m_stateIndex = 0;
    bool m_applyingState = false;
    bool m_updatingEffect = false;

    QTimer m_updateTimer;     // art arda gelen sinyalleri tek on izleme hesabina indirir
    QTimer m_resizeTimer;     // boyutlandirma bitince on izlemeyi yeniden olusturur
    QTimer m_commitTimer;     // kaydirici surukleme bitince tek geri-al adimi olusturur
};

#endif
