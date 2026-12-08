#include "historydialog.h"
#include "appdatabase.h"

#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPixmap>
#include <QProcess>
#include <QPushButton>
#include <QVBoxLayout>

namespace {
constexpr int kIdRole = Qt::UserRole;
constexpr int kPathRole = Qt::UserRole + 1;
constexpr int kIconSize = 72;
} // namespace

HistoryDialog::HistoryDialog(AppDatabase &db, QWidget *parent)
    : QDialog(parent)
    , m_db(db)
    , m_list(new QListWidget(this))
    , m_openButton(new QPushButton(tr("Open"), this))
    , m_folderButton(new QPushButton(tr("Show in folder"), this))
    , m_removeButton(new QPushButton(tr("Remove"), this))
    , m_clearButton(new QPushButton(tr("Clear all"), this))
{
    setWindowTitle(tr("History"));
    resize(560, 520);

    m_list->setIconSize(QSize(kIconSize, kIconSize));
    m_list->setUniformItemSizes(true);
    m_list->setSpacing(2);
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);

    auto *closeButton = new QPushButton(tr("Close"), this);
    m_openButton->setObjectName(QStringLiteral("primary"));

    auto *buttons = new QHBoxLayout;
    buttons->addWidget(m_removeButton);
    buttons->addWidget(m_clearButton);
    buttons->addStretch();
    buttons->addWidget(m_folderButton);
    buttons->addWidget(m_openButton);
    buttons->addWidget(closeButton);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->addWidget(m_list, 1);
    layout->addLayout(buttons);

    connect(m_list, &QListWidget::itemSelectionChanged, this, &HistoryDialog::updateButtons);
    connect(m_list, &QListWidget::itemActivated, this, &HistoryDialog::openSelected);
    connect(m_openButton, &QPushButton::clicked, this, &HistoryDialog::openSelected);
    connect(m_folderButton, &QPushButton::clicked, this, &HistoryDialog::showSelectedInFolder);
    connect(m_removeButton, &QPushButton::clicked, this, &HistoryDialog::removeSelected);
    connect(m_clearButton, &QPushButton::clicked, this, &HistoryDialog::clearAll);
    connect(closeButton, &QPushButton::clicked, this, &QDialog::reject);

    reload();
}

void HistoryDialog::reload()
{
    m_list->clear();
    const QList<AppDatabase::SavedImage> items = m_db.savedImages();
    for (const AppDatabase::SavedImage &entry : items) {
        QStringList lines{entry.name};
        QString details = QStringLiteral("%1 x %2").arg(entry.size.width()).arg(entry.size.height());
        if (!entry.operations.isEmpty())
            details += QStringLiteral("  ·  ") + entry.operations;
        lines << details << entry.date;

        auto *item = new QListWidgetItem(QPixmap::fromImage(entry.thumbnail), lines.join(QLatin1Char('\n')), m_list);
        item->setData(kIdRole, entry.id);
        item->setData(kPathRole, entry.path);
        item->setToolTip(entry.path);
    }

    if (items.isEmpty()) {
        auto *item = new QListWidgetItem(tr("Nothing saved yet."), m_list);
        item->setFlags(Qt::NoItemFlags);
    }
    m_clearButton->setEnabled(!items.isEmpty());
    if (!items.isEmpty())
        m_list->setCurrentRow(0);
    updateButtons();
}

QString HistoryDialog::selectedPath() const
{
    const QListWidgetItem *item = m_list->currentItem();
    return item && item->isSelected() ? item->data(kPathRole).toString() : QString();
}

void HistoryDialog::updateButtons()
{
    const bool has = !selectedPath().isEmpty();
    m_openButton->setEnabled(has);
    m_folderButton->setEnabled(has);
    m_removeButton->setEnabled(has);
}

void HistoryDialog::openSelected()
{
    const QString path = selectedPath();
    if (path.isEmpty())
        return;
    if (!QFileInfo::exists(path)) {
        QMessageBox::warning(this, tr("History"), tr("The file no longer exists:\n%1").arg(path));
        return;
    }
    emit openRequested(path);
    accept();
}

void HistoryDialog::showSelectedInFolder()
{
    const QString path = selectedPath();
    if (path.isEmpty())
        return;
    if (QFileInfo::exists(path))
        QProcess::startDetached(QStringLiteral("explorer.exe"), {QStringLiteral("/select,"), QDir::toNativeSeparators(path)});
    else
        QProcess::startDetached(QStringLiteral("explorer.exe"), {QDir::toNativeSeparators(QFileInfo(path).absolutePath())});
}

void HistoryDialog::removeSelected()
{
    const QListWidgetItem *item = m_list->currentItem();
    if (!item || !item->isSelected())
        return;
    m_db.removeSavedImage(item->data(kIdRole).toLongLong());
    reload();
}

void HistoryDialog::clearAll()
{
    const auto answer = QMessageBox::question(this, tr("Clear history"),
                                              tr("Remove all entries from the history? Your image files are not deleted."));
    if (answer != QMessageBox::Yes)
        return;
    m_db.clearSavedImages();
    reload();
}
