#include "mainwindow.h"
#include "appdatabase.h"
#include "histogramview.h"
#include "historydialog.h"
#include "imageview.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QButtonGroup>
#include <QCloseEvent>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QImageReader>
#include <QImageWriter>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QProcess>
#include <QScrollArea>
#include <QSlider>
#include <QSpinBox>
#include <QStandardPaths>
#include <QStatusBar>
#include <QToolButton>
#include <QVBoxLayout>

#include <opencv2/core.hpp>

#include <algorithm>

namespace {
using Mode = ProcessingSettings::Mode;

constexpr int kQualityDefault = 90;
constexpr int kUndoLimit = 100;
constexpr QSize kThumbSize(96, 72);
const char *const kDefaultProperty = "defaultValue";

const QString kKeyGeometry = QStringLiteral("window/geometry");
const QString kKeyOpenDir = QStringLiteral("dirs/open");
const QString kKeySaveDir = QStringLiteral("dirs/save");
const QString kKeyQuality = QStringLiteral("export/jpegQuality");
const QString kKeyLanguage = QStringLiteral("language");
const QString kKeyHistogram = QStringLiteral("view/histogramChannels");

QLabel *sectionTitle(const QString &text)
{
    auto *label = new QLabel(text);
    label->setObjectName(QStringLiteral("sectionTitle"));
    return label;
}

QString picturesDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
}

QString effectText(const char *text)
{
    return QCoreApplication::translate("ImageProcessing", text);
}
} // namespace

// ---------------------------------------------------------------- SliderControl

int MainWindow::SliderControl::value() const
{
    return slider->value();
}

void MainWindow::SliderControl::setValue(int v) const
{
    slider->setValue(v); // sayi kutusu sinyalle esitlenir
}

void MainWindow::SliderControl::setRange(int min, int max, int def) const
{
    slider->setRange(min, max);
    spin->setRange(min, max);
    slider->setProperty(kDefaultProperty, def);
}

// ---------------------------------------------------------------- kurulum

MainWindow::MainWindow(AppDatabase &db, QWidget *parent)
    : QMainWindow(parent)
    , m_db(db)
    , m_view(new ImageView(this))
    , m_infoLabel(new QLabel(this))
{
    setWindowTitle(QStringLiteral("ImagEditor"));
    setMinimumSize(820, 600);
    setAcceptDrops(true);

    createActions();
    createMenus();

    m_view->setObjectName(QStringLiteral("canvas"));
    m_view->setPlaceholder(tr("Drop an image here, or use Open."));

    // Orta alan: goruntu + altta efekt seridi
    auto *centerColumn = new QVBoxLayout;
    centerColumn->setContentsMargins(0, 0, 0, 0);
    centerColumn->setSpacing(0);
    centerColumn->addWidget(m_view, 1);
    centerColumn->addWidget(buildEffectStrip());

    auto *body = new QHBoxLayout;
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(0);
    body->addWidget(buildSidePanel());
    body->addLayout(centerColumn, 1);

    auto *central = new QWidget(this);
    auto *rootLayout = new QVBoxLayout(central);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);
    rootLayout->addWidget(buildTopBar());
    rootLayout->addLayout(body, 1);
    setCentralWidget(central);

    statusBar()->addPermanentWidget(m_infoLabel);
    statusBar()->setSizeGripEnabled(false);

    // Ayni olay dongusunde gelen tum degisiklikler tek on izleme hesabina iner.
    m_updateTimer.setSingleShot(true);
    m_updateTimer.setInterval(0);
    connect(&m_updateTimer, &QTimer::timeout, this, &MainWindow::renderPreview);

    m_resizeTimer.setSingleShot(true);
    m_resizeTimer.setInterval(120);
    connect(&m_resizeTimer, &QTimer::timeout, this, &MainWindow::rebuildPreview);

    // Kaydirici surukleme boyunca yuzlerce adim yerine tek bir geri-al adimi.
    m_commitTimer.setSingleShot(true);
    m_commitTimer.setInterval(400);
    connect(&m_commitTimer, &QTimer::timeout, this, &MainWindow::commitState);

    if (!m_db.isOpen())
        statusBar()->showMessage(tr("Local database unavailable: %1").arg(m_db.lastError()));

    if (!restoreGeometry(m_db.value(kKeyGeometry).toByteArray()))
        resize(1240, 820);

    qApp->installEventFilter(this);
    applyState(EditState{});
}

void MainWindow::createActions()
{
    const auto make = [this](const QString &text, const QKeySequence &shortcut, auto slot) {
        auto *action = new QAction(text, this);
        if (!shortcut.isEmpty())
            action->setShortcut(shortcut);
        connect(action, &QAction::triggered, this, slot);
        addAction(action);
        return action;
    };

    m_openAction = make(tr("Open..."), QKeySequence::Open, &MainWindow::openImage);
    m_saveAction = make(tr("Save as..."), QKeySequence(QStringLiteral("Ctrl+S")), &MainWindow::saveImage);
    m_closeAction = make(tr("Close image"), QKeySequence(QStringLiteral("Ctrl+W")), &MainWindow::closeImage);

    m_undoAction = make(tr("Undo"), QKeySequence::Undo, &MainWindow::undo);
    m_redoAction = make(tr("Redo"), QKeySequence(), &MainWindow::redo);
    m_redoAction->setShortcuts({QKeySequence(QStringLiteral("Ctrl+Y")), QKeySequence(QStringLiteral("Ctrl+Shift+Z"))});
    m_resetAction = make(tr("Reset all"), QKeySequence(), &MainWindow::resetAll);

    m_rotateLeftAction = make(tr("Rotate left"), QKeySequence(QStringLiteral("Ctrl+L")), [this] { rotate(false); });
    m_rotateRightAction = make(tr("Rotate right"), QKeySequence(QStringLiteral("Ctrl+R")), [this] { rotate(true); });
    m_flipHAction = make(tr("Flip horizontal"), QKeySequence(QStringLiteral("H")), [this] { flip(Qt::Horizontal); });
    m_flipVAction = make(tr("Flip vertical"), QKeySequence(QStringLiteral("V")), [this] { flip(Qt::Vertical); });

    m_cropAction = new QAction(tr("Crop"), this);
    m_cropAction->setCheckable(true);
    m_cropAction->setShortcut(QKeySequence(QStringLiteral("C")));
    connect(m_cropAction, &QAction::toggled, this, &MainWindow::setCropMode);
    addAction(m_cropAction);

    m_applyCropAction = make(tr("Apply crop"), QKeySequence(), [this] { finishCrop(true); });
    m_applyCropAction->setShortcuts({QKeySequence(Qt::Key_Return), QKeySequence(Qt::Key_Enter)});
    m_cancelCropAction = make(tr("Cancel crop"), QKeySequence(Qt::Key_Escape), [this] { finishCrop(false); });

    m_historyAction = make(tr("History..."), QKeySequence(QStringLiteral("Ctrl+H")), &MainWindow::openHistory);

    // Ust cubuktaki kisa adlar; menude uzun adlar kalir.
    m_openAction->setIconText(tr("Open"));
    m_saveAction->setIconText(tr("Save"));
    m_closeAction->setIconText(tr("Close"));
    m_historyAction->setIconText(tr("History"));

    // Ipuclarinda kisayol da gorunur.
    for (QAction *action : actions()) {
        if (!action->shortcut().isEmpty())
            action->setToolTip(QStringLiteral("%1  (%2)").arg(action->iconText(), action->shortcut().toString(QKeySequence::NativeText)));
    }
}

void MainWindow::createMenus()
{
    QMenu *file = menuBar()->addMenu(tr("&File"));
    file->addAction(m_openAction);
    m_recentMenu = file->addMenu(tr("Open recent"));
    m_recentMenu->setToolTipsVisible(true);
    connect(m_recentMenu, &QMenu::aboutToShow, this, &MainWindow::updateRecentMenu); // yalnizca acilinca sorgula
    file->addAction(m_saveAction);
    file->addAction(m_closeAction);
    file->addSeparator();
    file->addAction(tr("Exit"), QKeySequence(QStringLiteral("Ctrl+Q")), this, &QWidget::close);

    QMenu *edit = menuBar()->addMenu(tr("&Edit"));
    edit->addAction(m_undoAction);
    edit->addAction(m_redoAction);
    edit->addSeparator();
    edit->addAction(m_resetAction);

    QMenu *image = menuBar()->addMenu(tr("&Image"));
    image->addAction(m_rotateLeftAction);
    image->addAction(m_rotateRightAction);
    image->addAction(m_flipHAction);
    image->addAction(m_flipVAction);
    image->addSeparator();
    image->addAction(m_cropAction);

    QMenu *view = menuBar()->addMenu(tr("&View"));
    view->addAction(m_historyAction);
    QAction *compareHint = view->addAction(tr("Compare with original (hold Space)"));
    compareHint->setEnabled(false);
    view->addSeparator();

    QMenu *language = view->addMenu(tr("Language"));
    m_languageGroup = new QActionGroup(this);
    const QString current = m_db.value(kKeyLanguage, QStringLiteral("system")).toString();
    const QList<QPair<QString, QString>> languages = {
        {QStringLiteral("system"), tr("System default")},
        {QStringLiteral("en"), QStringLiteral("English")},
        {QStringLiteral("tr"), QStringLiteral("Türkçe")},
    };
    for (const auto &[code, name] : languages) {
        QAction *action = language->addAction(name);
        action->setCheckable(true);
        action->setChecked(code == current);
        action->setData(code);
        m_languageGroup->addAction(action);
    }
    connect(m_languageGroup, &QActionGroup::triggered, this,
            [this](QAction *action) { setLanguage(action->data().toString()); });
}

QWidget *MainWindow::buildTopBar()
{
    const auto button = [](QAction *action) {
        auto *b = new QToolButton;
        b->setDefaultAction(action);
        b->setToolButtonStyle(Qt::ToolButtonTextOnly);
        return b;
    };

    auto *topBar = new QWidget(this);
    topBar->setObjectName(QStringLiteral("topBar"));
    auto *layout = new QHBoxLayout(topBar);
    layout->setContentsMargins(12, 8, 12, 8);
    layout->setSpacing(6);

    layout->addWidget(button(m_openAction));
    layout->addWidget(button(m_closeAction));
    layout->addSpacing(14);
    layout->addWidget(button(m_undoAction));
    layout->addWidget(button(m_redoAction));
    layout->addStretch();
    layout->addWidget(button(m_historyAction));

    m_compareButton = new QToolButton(topBar);
    m_compareButton->setText(tr("Compare"));
    m_compareButton->setToolTip(tr("Hold to see the original (or hold Space)"));
    connect(m_compareButton, &QToolButton::pressed, this, [this] { setComparing(true); });
    connect(m_compareButton, &QToolButton::released, this, [this] { setComparing(false); });
    layout->addWidget(m_compareButton);

    QToolButton *save = button(m_saveAction);
    save->setObjectName(QStringLiteral("primary"));
    layout->addWidget(save);
    return topBar;
}

QWidget *MainWindow::buildEffectStrip()
{
    // Her efekt, acik goruntunun kucuk bir kopyasiyla on izlenir; tikla ve sec.
    m_effectStrip = new QListWidget(this);
    m_effectStrip->setObjectName(QStringLiteral("effectStrip"));
    m_effectStrip->setViewMode(QListView::IconMode);
    m_effectStrip->setFlow(QListView::LeftToRight);
    m_effectStrip->setWrapping(false);
    m_effectStrip->setMovement(QListView::Static);
    m_effectStrip->setUniformItemSizes(true);
    m_effectStrip->setIconSize(kThumbSize);
    m_effectStrip->setGridSize(QSize(kThumbSize.width() + 18, kThumbSize.height() + 34));
    m_effectStrip->setFixedHeight(kThumbSize.height() + 58);
    m_effectStrip->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_effectStrip->setSelectionMode(QAbstractItemView::SingleSelection);

    for (const EffectInfo &effect : kEffects) {
        auto *item = new QListWidgetItem(effectText(effect.name), m_effectStrip);
        item->setTextAlignment(Qt::AlignHCenter | Qt::AlignTop);
        item->setSizeHint(m_effectStrip->gridSize());
    }

    connect(m_effectStrip, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row < 0 || m_applyingState)
            return;
        updateEffectControls();
        onControlChanged();
        scheduleUpdate();
    });
    return m_effectStrip;
}

MainWindow::SliderControl MainWindow::addSlider(QVBoxLayout *layout, const QString &text, int min, int max, int def)
{
    // Ust satir: ad ve elle yazilabilen deger. Alt satir: kaydirici.
    SliderControl c;
    c.row = new QWidget;
    c.row->setObjectName(QStringLiteral("sliderRow"));
    c.grid = new QGridLayout(c.row);
    c.grid->setContentsMargins(0, 2, 0, 4);
    c.grid->setHorizontalSpacing(6);
    c.grid->setVerticalSpacing(2);

    c.label = new QLabel(text);
    c.spin = new QSpinBox;
    c.spin->setButtonSymbols(QAbstractSpinBox::NoButtons);
    c.spin->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    c.spin->setKeyboardTracking(false); // Enter ya da odak degisince uygulanir; her tusta yeniden hesaplanmaz
    c.spin->setFixedWidth(54);
    c.spin->setToolTip(tr("Type a value and press Enter"));

    c.slider = new QSlider(Qt::Horizontal);
    c.slider->setFocusPolicy(Qt::TabFocus);
    c.slider->setToolTip(tr("Double-click to reset"));
    c.setRange(min, max, def);
    c.slider->setValue(def);
    c.spin->setValue(def);

    c.grid->addWidget(c.label, 0, 0);
    c.grid->setColumnStretch(0, 1);
    c.grid->addWidget(c.spin, 0, 2);
    c.grid->addWidget(c.slider, 1, 0, 1, 3);
    layout->addWidget(c.row);

    connect(c.slider, &QSlider::valueChanged, c.spin, &QSpinBox::setValue);
    connect(c.spin, &QSpinBox::valueChanged, c.slider, &QSlider::setValue);
    connect(c.slider, &QSlider::valueChanged, this, [this] {
        scheduleUpdate();
        onControlChanged();
    });
    return c;
}

QWidget *MainWindow::buildSidePanel()
{
    auto *panel = new QWidget;
    panel->setObjectName(QStringLiteral("sidePanel"));
    m_sidePanel = panel;

    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(16, 14, 18, 16); // sagda kaydirma cubuguna yer
    layout->setSpacing(4);

    const auto smallButton = [](const QString &text) {
        auto *b = new QToolButton;
        b->setText(text);
        b->setObjectName(QStringLiteral("small"));
        b->setFocusPolicy(Qt::TabFocus);
        return b;
    };

    // Histogram
    auto *histHeader = new QHBoxLayout;
    histHeader->addWidget(sectionTitle(tr("Histogram")));
    histHeader->addStretch();
    auto *rgbButton = smallButton(QStringLiteral("RGB"));
    auto *lumaButton = smallButton(tr("Luminance"));
    auto *channelGroup = new QButtonGroup(this);
    for (QToolButton *b : {rgbButton, lumaButton}) {
        b->setCheckable(true);
        channelGroup->addButton(b);
        histHeader->addWidget(b);
    }
    layout->addLayout(histHeader);
    m_histogram = new HistogramView(panel);
    layout->addWidget(m_histogram);
    const bool luma = m_db.value(kKeyHistogram).toString() == QLatin1String("luma");
    (luma ? lumaButton : rgbButton)->setChecked(true);
    m_histogram->setChannels(luma ? HistogramView::Channels::Luminance : HistogramView::Channels::Rgb);
    connect(rgbButton, &QToolButton::toggled, this, [this](bool on) {
        m_histogram->setChannels(on ? HistogramView::Channels::Rgb : HistogramView::Channels::Luminance);
        m_db.setValue(kKeyHistogram, on ? QStringLiteral("rgb") : QStringLiteral("luma"));
    });

    // Efekt (secim alttaki seritte)
    layout->addSpacing(12);
    layout->addWidget(sectionTitle(tr("Effect")));
    m_effectName = new QLabel(panel);
    m_effectName->setObjectName(QStringLiteral("effectName"));
    layout->addWidget(m_effectName);
    m_effectHint = new QLabel(tr("Pick an effect from the strip below the image."), panel);
    m_effectHint->setObjectName(QStringLiteral("hint"));
    m_effectHint->setWordWrap(true);
    layout->addWidget(m_effectHint);

    m_param = addSlider(layout, QString(), 0, 1, 0);
    m_autoThresholdButton = smallButton(tr("Auto"));
    m_autoThresholdButton->setToolTip(tr("Find the best threshold for this image"));
    m_param.grid->addWidget(m_autoThresholdButton, 0, 1);
    connect(m_autoThresholdButton, &QToolButton::clicked, this, &MainWindow::applyAutoThreshold);
    connect(m_param.slider, &QSlider::valueChanged, this, [this](int value) {
        if (!m_updatingEffect)
            m_params[static_cast<size_t>(currentMode())] = value;
    });
    m_amount = addSlider(layout, tr("Strength (%)"), 0, 100, 100);

    // Donusturme
    layout->addSpacing(12);
    layout->addWidget(sectionTitle(tr("Transform")));
    auto *grid = new QGridLayout;
    grid->setSpacing(6);
    const QList<QAction *> transforms = {m_rotateLeftAction, m_rotateRightAction, m_flipHAction, m_flipVAction, m_cropAction};
    for (int i = 0; i < transforms.size(); ++i) {
        auto *button = new QToolButton;
        button->setDefaultAction(transforms[i]);
        button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        button->setFocusPolicy(Qt::TabFocus);
        const bool last = i == transforms.size() - 1;
        grid->addWidget(button, i / 2, last ? 0 : i % 2, 1, last ? 2 : 1);
    }
    layout->addLayout(grid);

    // Ayarlar
    layout->addSpacing(12);
    layout->addWidget(sectionTitle(tr("Adjustments")));
    m_brightness = addSlider(layout, tr("Brightness"), -100, 100, 0);
    m_contrast = addSlider(layout, tr("Contrast"), -100, 100, 0);
    m_saturation = addSlider(layout, tr("Saturation"), -100, 100, 0);
    m_warmth = addSlider(layout, tr("Warmth"), -100, 100, 0);
    m_sharpness = addSlider(layout, tr("Sharpness"), 0, 100, 0);
    m_blur = addSlider(layout, tr("Blur"), 0, 50, 0);
    m_vignette = addSlider(layout, tr("Vignette"), 0, 100, 0);

    // Disa aktarma
    layout->addSpacing(12);
    layout->addWidget(sectionTitle(tr("Export")));
    m_quality = addSlider(layout, tr("JPEG quality"), 10, 100, kQualityDefault);
    disconnect(m_quality.slider, &QSlider::valueChanged, this, nullptr); // on izlemeyi etkilemez
    m_quality.setValue(m_db.value(kKeyQuality, kQualityDefault).toInt());

    layout->addSpacing(10);
    auto *reset = new QToolButton;
    reset->setDefaultAction(m_resetAction);
    reset->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    reset->setFocusPolicy(Qt::TabFocus);
    layout->addWidget(reset);
    layout->addStretch();

    auto *scroll = new QScrollArea(this);
    scroll->setObjectName(QStringLiteral("sideScroll"));
    scroll->setWidget(panel);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setFixedWidth(292);
    return scroll;
}

// ---------------------------------------------------------------- dosya

void MainWindow::openImage()
{
    QStringList patterns;
    for (const QByteArray &format : QImageReader::supportedImageFormats())
        patterns << QStringLiteral("*.") + QString::fromLatin1(format);
    const QString filter = tr("Images (%1)").arg(patterns.join(QLatin1Char(' '))) + QStringLiteral(";;")
                           + tr("All files (*)");

    const QString dir = m_db.value(kKeyOpenDir, picturesDir()).toString();
    const QString fileName = QFileDialog::getOpenFileName(this, tr("Open Image"), dir, filter);
    if (!fileName.isEmpty())
        loadImage(fileName);
}

void MainWindow::loadImage(const QString &fileName)
{
    QImageReader reader(fileName);
    reader.setAutoTransform(true);
    const QImage image = reader.read();
    if (image.isNull()) {
        QMessageBox::warning(this, tr("Open Image"),
                             tr("Failed to load image.\n%1").arg(reader.errorString()));
        m_db.removeRecentFile(fileName);
        return;
    }

    finishCrop(false);
    m_commitTimer.stop();
    m_source = ImageProcessingService::normalize(image);
    m_sourcePath = fileName;
    m_base = QImage(); // geometri ayni olsa da taban yeniden olusturulsun
    m_db.addRecentFile(fileName);
    m_db.setValue(kKeyOpenDir, QFileInfo(fileName).absolutePath());
    setWindowTitle(QStringLiteral("%1 - ImagEditor").arg(QFileInfo(fileName).fileName()));

    m_states = {EditState{}};
    m_stateIndex = 0;
    applyState(EditState{}); // tabani, on izlemeyi ve efekt kucuk resimlerini olusturur
}

void MainWindow::closeImage()
{
    finishCrop(false);
    m_commitTimer.stop();
    setComparing(false);
    m_source = m_base = m_preview = QImage();
    m_sourcePath.clear();
    m_view->clear();
    m_histogram->clear();
    m_infoLabel->clear();
    setWindowTitle(QStringLiteral("ImagEditor"));
    m_states = {EditState{}};
    m_stateIndex = 0;
    applyState(EditState{});
}

void MainWindow::saveImage()
{
    if (m_source.isNull())
        return;
    finishCrop(false);
    flushPendingCommit();

    // Yalnizca bu kurulumda yazilabilen bicimler listelenir.
    struct Format { QByteArray key; QString filter; };
    const QList<Format> known = {
        {"jpg", tr("JPEG image (*.jpg *.jpeg)")},
        {"png", tr("PNG image (*.png)")},
        {"bmp", tr("Bitmap image (*.bmp)")},
        {"webp", tr("WebP image (*.webp)")},
        {"tif", tr("TIFF image (*.tif *.tiff)")},
    };
    const QList<QByteArray> writable = QImageWriter::supportedImageFormats();
    QStringList filters;
    for (const Format &format : known) {
        if (writable.contains(format.key))
            filters << format.filter;
    }

    const QString dir = m_db.value(kKeySaveDir, QFileInfo(m_sourcePath).absolutePath()).toString();
    const QString suggested = QDir(dir).filePath(QFileInfo(m_sourcePath).completeBaseName() + QStringLiteral("_edited.jpg"));
    QString selectedFilter = filters.value(0);
    QString fileName = QFileDialog::getSaveFileName(this, tr("Save Image"), suggested,
                                                    filters.join(QStringLiteral(";;")), &selectedFilter);
    if (fileName.isEmpty())
        return;

    if (QFileInfo(fileName).suffix().isEmpty()) {
        // "JPEG image (*.jpg *.jpeg)" -> ".jpg"
        const qsizetype star = selectedFilter.indexOf(QStringLiteral("*."));
        if (star >= 0)
            fileName += selectedFilter.mid(star + 1).section(QLatin1Char(' '), 0, 0).remove(QLatin1Char(')'));
    }

    const ProcessingSettings settings = currentState().filters;
    QImage result;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    try {
        result = ImageProcessingService::process(m_base, settings); // tam cozunurluk yalnizca burada
    } catch (const cv::Exception &) {
        result = QImage();
    }
    QApplication::restoreOverrideCursor();
    if (result.isNull()) {
        QMessageBox::critical(this, tr("Save Image"), tr("This image cannot be processed."));
        return;
    }

    QImageWriter writer(fileName);
    const QString suffix = QFileInfo(fileName).suffix().toLower();
    const int quality = m_quality.value();
    if (suffix == QLatin1String("jpg") || suffix == QLatin1String("jpeg") || suffix == QLatin1String("webp"))
        writer.setQuality(quality);
    if (!writer.write(result)) {
        QMessageBox::warning(this, tr("Save Image"), tr("Failed to save image.\n%1").arg(writer.errorString()));
        return;
    }

    m_db.setValue(kKeySaveDir, QFileInfo(fileName).absolutePath());
    m_db.setValue(kKeyQuality, quality);

    const QStringList operations = m_geometry.describe() + settings.describe();
    if (m_db.addSavedImage(fileName, operations, result))
        statusBar()->showMessage(tr("Saved to %1").arg(QDir::toNativeSeparators(fileName)), 5000);
    else
        statusBar()->showMessage(tr("Saved, but history was not updated: %1").arg(m_db.lastError()), 8000);
}

void MainWindow::openHistory()
{
    HistoryDialog dialog(m_db, this);
    connect(&dialog, &HistoryDialog::openRequested, this, &MainWindow::loadImage);
    dialog.exec();
}

void MainWindow::updateRecentMenu()
{
    m_recentMenu->clear();
    const QStringList files = m_db.recentFiles();
    for (int i = 0; i < files.size(); ++i) {
        const QString path = files[i];
        QAction *action = m_recentMenu->addAction(QStringLiteral("&%1  %2").arg(i + 1).arg(QFileInfo(path).fileName()));
        action->setToolTip(path);
        connect(action, &QAction::triggered, this, [this, path] {
            if (QFileInfo::exists(path)) {
                loadImage(path);
            } else {
                m_db.removeRecentFile(path);
                QMessageBox::warning(this, tr("Open recent"), tr("The file no longer exists:\n%1").arg(path));
            }
        });
    }
    if (files.isEmpty()) {
        m_recentMenu->addAction(tr("No recent files"))->setEnabled(false);
        return;
    }
    m_recentMenu->addSeparator();
    m_recentMenu->addAction(tr("Clear list"), this, [this] { m_db.clearRecentFiles(); });
}

void MainWindow::setLanguage(const QString &code)
{
    m_db.setValue(kKeyLanguage, code);
    const auto answer = QMessageBox::question(this, tr("Language"),
                                              tr("The new language is used after a restart. Restart now?"));
    if (answer == QMessageBox::Yes && close())
        QProcess::startDetached(QCoreApplication::applicationFilePath(), {});
}

// ---------------------------------------------------------------- duzenleme durumu

ProcessingSettings::Mode MainWindow::currentMode() const
{
    return static_cast<Mode>(std::max(0, m_effectStrip->currentRow()));
}

MainWindow::EditState MainWindow::currentState() const
{
    EditState state;
    ProcessingSettings &s = state.filters;
    s.mode = currentMode();
    s.params = m_params;
    s.amount = m_amount.value();
    s.brightness = m_brightness.value();
    s.contrast = m_contrast.value();
    s.saturation = m_saturation.value();
    s.warmth = m_warmth.value();
    s.sharpness = m_sharpness.value();
    s.blur = m_blur.value();
    s.vignette = m_vignette.value();
    state.geometry = m_geometry;
    return state;
}

void MainWindow::applyState(const EditState &state)
{
    m_applyingState = true;
    const ProcessingSettings &s = state.filters;
    m_params = s.params;
    m_effectStrip->setCurrentRow(static_cast<int>(s.mode));
    m_amount.setValue(s.amount);
    m_brightness.setValue(s.brightness);
    m_contrast.setValue(s.contrast);
    m_saturation.setValue(s.saturation);
    m_warmth.setValue(s.warmth);
    m_sharpness.setValue(s.sharpness);
    m_blur.setValue(s.blur);
    m_vignette.setValue(s.vignette);
    updateEffectControls();
    m_applyingState = false;

    refreshControls();
    setImageGeometry(state.geometry); // geometri degistiyse hemen cizer, bekleyen guncellemeyi iptal eder
}

void MainWindow::updateEffectControls()
{
    // Tek bir efekt ayari kaydiricisi, secili efektin adi ve araligiyla yeniden kurulur.
    const Mode mode = currentMode();
    const EffectInfo &info = kEffects[static_cast<size_t>(mode)];
    const bool original = mode == Mode::Original;

    m_effectName->setText(effectText(info.name));
    m_effectName->setVisible(!original);
    m_effectHint->setVisible(original);
    m_amount.row->setVisible(!original);

    m_param.row->setVisible(info.paramName != nullptr);
    if (info.paramName) {
        m_updatingEffect = true;
        m_param.label->setText(effectText(info.paramName));
        m_param.setRange(info.min, info.max, info.def);
        m_param.setValue(m_params[static_cast<size_t>(mode)]);
        m_updatingEffect = false;
    }
    m_autoThresholdButton->setVisible(mode == Mode::Threshold);
}

void MainWindow::applyAutoThreshold()
{
    if (m_preview.isNull())
        return;
    // Esik, tonlama ayarlari uygulanmis goruntu uzerinde hesaplanir.
    ProcessingSettings toned = currentState().filters;
    toned.mode = Mode::Original;
    toned.sharpness = toned.blur = toned.vignette = 0;
    m_param.setValue(ImageProcessingService::autoThreshold(
        ImageProcessingService::process(m_preview, toned, m_previewScale)));
}

void MainWindow::onControlChanged()
{
    if (m_applyingState || m_updatingEffect || m_source.isNull())
        return;
    m_commitTimer.start();
    updateActions();
}

void MainWindow::flushPendingCommit()
{
    if (m_commitTimer.isActive()) {
        m_commitTimer.stop();
        commitState();
    }
}

void MainWindow::commitState()
{
    if (m_source.isNull())
        return;
    const EditState state = currentState();
    if (state == m_states[m_stateIndex]) {
        updateActions();
        return;
    }
    m_states.resize(m_stateIndex + 1); // yinele dali atilir
    m_states.append(state);
    if (m_states.size() > kUndoLimit)
        m_states.removeFirst();
    m_stateIndex = int(m_states.size()) - 1;
    updateActions();
}

void MainWindow::undo()
{
    finishCrop(false);
    flushPendingCommit();
    if (m_stateIndex > 0)
        applyState(m_states[--m_stateIndex]);
}

void MainWindow::redo()
{
    finishCrop(false);
    flushPendingCommit();
    if (m_stateIndex + 1 < m_states.size())
        applyState(m_states[++m_stateIndex]);
}

void MainWindow::resetAll()
{
    finishCrop(false);
    flushPendingCommit();
    applyState(EditState{});
    commitState();
}

void MainWindow::updateActions()
{
    const bool hasImage = !m_source.isNull();
    const bool cropping = m_view->cropMode();

    m_undoAction->setEnabled(hasImage && (m_stateIndex > 0 || m_commitTimer.isActive()));
    m_redoAction->setEnabled(hasImage && m_stateIndex + 1 < m_states.size());
    for (QAction *action : {m_saveAction, m_closeAction, m_resetAction, m_rotateLeftAction,
                            m_rotateRightAction, m_flipHAction, m_flipVAction, m_cropAction})
        action->setEnabled(hasImage);
    m_compareButton->setEnabled(hasImage && !cropping);
    m_applyCropAction->setEnabled(cropping);
    m_cancelCropAction->setEnabled(cropping);
}

// ---------------------------------------------------------------- geometri

void MainWindow::rotate(bool clockwise)
{
    if (m_source.isNull())
        return;
    finishCrop(false);
    flushPendingCommit();
    ImageGeometry geometry = m_geometry;
    geometry.rotate(clockwise);
    setImageGeometry(geometry);
    commitState();
}

void MainWindow::flip(Qt::Orientation orientation)
{
    if (m_source.isNull())
        return;
    finishCrop(false);
    flushPendingCommit();
    ImageGeometry geometry = m_geometry;
    geometry.flip(orientation);
    setImageGeometry(geometry);
    commitState();
}

void MainWindow::setCropMode(bool on)
{
    if (on) {
        if (m_source.isNull()) {
            m_cropAction->setChecked(false);
            return;
        }
        setComparing(false);
        m_cancelCrop = false;
        m_view->setCropMode(true);
        statusBar()->showMessage(tr("Drag to select an area. Enter applies, Esc cancels."));
        updateActions();
        renderPreview();
        return;
    }

    if (!m_view->cropMode())
        return;
    const QRectF selection = m_view->cropSelection();
    const bool apply = !m_cancelCrop && !selection.isEmpty();
    m_cancelCrop = false;
    m_view->setCropMode(false);
    statusBar()->clearMessage();

    if (apply) {
        flushPendingCommit();
        ImageGeometry geometry = m_geometry;
        geometry.applyCrop(selection);
        setImageGeometry(geometry);
        commitState();
    } else {
        renderPreview();
    }
    updateActions();
}

void MainWindow::finishCrop(bool apply)
{
    if (!m_view->cropMode())
        return;
    m_cancelCrop = !apply;
    m_cropAction->setChecked(false); // setCropMode(false) tetiklenir
}

void MainWindow::setImageGeometry(const ImageGeometry &geometry)
{
    if (geometry == m_geometry && (!m_base.isNull() || m_source.isNull()))
        return;
    m_geometry = geometry;
    rebuildBase();
}

// ---------------------------------------------------------------- on izleme

void MainWindow::refreshControls()
{
    const bool hasImage = !m_source.isNull();
    m_sidePanel->setEnabled(hasImage);
    m_effectStrip->setVisible(hasImage);
    updateActions();
    scheduleUpdate();
}

void MainWindow::scheduleUpdate()
{
    if (!m_preview.isNull())
        m_updateTimer.start();
}

void MainWindow::rebuildBase()
{
    if (m_source.isNull())
        return;
    // Geometri yalnizca degistiginde tam cozunurlukte uygulanir; filtreler bunu tekrar etmez.
    m_base = m_geometry.apply(m_source);
    m_infoLabel->setText(QStringLiteral("%1 x %2").arg(m_base.width()).arg(m_base.height()));
    rebuildThumbnails();
    rebuildPreview();
}

void MainWindow::rebuildPreview()
{
    if (m_base.isNull())
        return;

    // On izleme, tuvalin fiziksel piksel boyutuna kucultulur; filtreler bu kucuk kopyada calisir.
    const QSize target = m_view->size() * m_view->devicePixelRatioF();
    const double scale = std::min({1.0,
                                   double(target.width()) / m_base.width(),
                                   double(target.height()) / m_base.height()});
    if (scale < 1.0) {
        m_preview = ImageProcessingService::normalize(
            m_base.scaled(m_base.size() * scale, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        m_previewScale = double(m_preview.width()) / m_base.width();
    } else {
        m_preview = m_base;
        m_previewScale = 1.0;
    }
    renderPreview();
}

void MainWindow::rebuildThumbnails()
{
    // Kucuk resimler yalnizca goruntu ya da geometri degisince olusturulur (12 x ~100 px: cok ucuz).
    const qreal dpr = devicePixelRatioF();
    const QSize size = kThumbSize * dpr;
    QImage tile = m_base.scaled(size, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    tile = ImageProcessingService::normalize(
        tile.copy((tile.width() - size.width()) / 2, (tile.height() - size.height()) / 2, size.width(), size.height()));

    for (int i = 0; i < m_effectStrip->count(); ++i) {
        ProcessingSettings s;
        s.mode = static_cast<Mode>(i);
        QImage thumb;
        try {
            thumb = ImageProcessingService::process(tile, s, double(tile.width()) / m_base.width());
        } catch (const cv::Exception &) {
            thumb = tile;
        }
        QPixmap pixmap = QPixmap::fromImage(thumb);
        pixmap.setDevicePixelRatio(dpr);
        // Secili ogede de ayni resim: Qt varsayilan olarak secili simgeyi vurgu rengiyle boyar.
        QIcon icon(pixmap);
        icon.addPixmap(pixmap, QIcon::Selected);
        m_effectStrip->item(i)->setIcon(icon);
    }
}

void MainWindow::renderPreview()
{
    m_updateTimer.stop();
    if (m_preview.isNull())
        return;

    // Karsilastirma ve kirpma sirasinda filtresiz goruntu gosterilir.
    QImage shown = m_preview;
    if (m_comparing || m_view->cropMode()) {
        m_view->setBadge(m_comparing ? tr("Original") : QString());
    } else {
        m_view->setBadge(QString());
        try {
            shown = ImageProcessingService::process(m_preview, currentState().filters, m_previewScale);
        } catch (const cv::Exception &) {
            statusBar()->showMessage(tr("This image cannot be processed with the current settings."), 4000);
        }
    }
    m_view->setImage(shown);
    m_histogram->setData(ImageProcessingService::histogram(shown));
}

void MainWindow::setComparing(bool on)
{
    on = on && !m_preview.isNull() && !m_view->cropMode();
    if (m_comparing == on)
        return;
    m_comparing = on;
    m_compareButton->setDown(on);
    renderPreview();
}

// ---------------------------------------------------------------- olaylar

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    switch (event->type()) {
    case QEvent::KeyPress:
    case QEvent::KeyRelease: {
        // Space basili tutuldugu surece orijinal gosterilir (odak bir dugmedeyse dugmenin isi bozulmaz).
        auto *key = static_cast<QKeyEvent *>(event);
        if (key->key() == Qt::Key_Space && !key->isAutoRepeat() && isActiveWindow()
            && !qobject_cast<QAbstractButton *>(QApplication::focusWidget())) {
            const bool press = event->type() == QEvent::KeyPress;
            if (!press || (!m_preview.isNull() && !m_view->cropMode())) {
                setComparing(press);
                return true;
            }
        }
        break;
    }
    case QEvent::MouseButtonDblClick:
        // Kaydiriciya cift tiklama varsayilan degere dondurur.
        if (auto *slider = qobject_cast<QSlider *>(watched); slider && slider->property(kDefaultProperty).isValid()) {
            slider->setValue(slider->property(kDefaultProperty).toInt());
            return true;
        }
        break;
    case QEvent::Resize:
        // Tuval boyutu degisince (pencere, efekt seridi) on izleme yeniden olusturulur.
        if (watched == m_view && !m_base.isNull())
            m_resizeTimer.start();
        break;
    case QEvent::ApplicationDeactivate:
        setComparing(false);
        break;
    default:
        break;
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    m_db.setValue(kKeyGeometry, saveGeometry());
    m_db.setValue(kKeyQuality, m_quality.value());
    QMainWindow::closeEvent(event);
}

void MainWindow::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls())
        event->acceptProposedAction();
}

void MainWindow::dropEvent(QDropEvent *event)
{
    const QList<QUrl> urls = event->mimeData()->urls();
    if (!urls.isEmpty() && urls.first().isLocalFile())
        loadImage(urls.first().toLocalFile());
}
