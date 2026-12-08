#ifndef APPDATABASE_H
#define APPDATABASE_H

#include <QDateTime>
#include <QImage>
#include <QList>
#include <QSqlDatabase>
#include <QString>
#include <QStringList>
#include <QVariant>

// Kullanicinin bu bilgisayardaki tum uygulama verisi tek bir yerel SQLite dosyasinda tutulur:
//   %LOCALAPPDATA%\ImagEditor\history.db
// - images   : kaydedilen goruntulerin gecmisi (kucuk onizleme ile)
// - recent   : son acilan dosyalar
// - settings : pencere konumu, dil, JPEG kalitesi gibi tercihler
class AppDatabase
{
public:
    struct SavedImage
    {
        qint64 id = 0;
        QString name;
        QString path;
        QString operations;
        QSize size;
        QImage thumbnail;
        QString date;
    };

    AppDatabase();
    ~AppDatabase();

    bool open();
    bool isOpen() const { return m_db.isOpen(); }
    QString lastError() const { return m_error; }
    QString filePath() const { return m_path; }

    // Gecmis
    bool addSavedImage(const QString &filePath, const QStringList &operations, const QImage &image);
    QList<SavedImage> savedImages(int limit = 500) const;
    bool removeSavedImage(qint64 id);
    bool clearSavedImages();

    // Son acilan dosyalar
    void addRecentFile(const QString &filePath);
    void removeRecentFile(const QString &filePath);
    QStringList recentFiles(int limit = 10) const;
    void clearRecentFiles();

    // Tercihler
    QVariant value(const QString &key, const QVariant &fallback = {}) const;
    void setValue(const QString &key, const QVariant &value);

private:
    bool exec(const QString &sql);

    QSqlDatabase m_db;
    QString m_path;
    mutable QString m_error;
};

#endif
