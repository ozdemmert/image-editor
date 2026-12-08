#ifndef HISTORYDIALOG_H
#define HISTORYDIALOG_H

#include <QDialog>

class AppDatabase;
class QListWidget;
class QPushButton;

// Kaydedilen goruntulerin listesi (yerel veritabanindan okunur).
class HistoryDialog : public QDialog
{
    Q_OBJECT

public:
    explicit HistoryDialog(AppDatabase &db, QWidget *parent = nullptr);

signals:
    void openRequested(const QString &path);

private:
    void reload();
    void updateButtons();
    void openSelected();
    void showSelectedInFolder();
    void removeSelected();
    void clearAll();
    QString selectedPath() const;

    AppDatabase &m_db;
    QListWidget *m_list;
    QPushButton *m_openButton;
    QPushButton *m_folderButton;
    QPushButton *m_removeButton;
    QPushButton *m_clearButton;
};

#endif
