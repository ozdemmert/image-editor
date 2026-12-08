#include "appdatabase.h"

#include <QBuffer>
#include <QDir>
#include <QFileInfo>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>

namespace {
const QString kConnection = QStringLiteral("appdata");
constexpr int kThumbnailSize = 256;
constexpr int kRecentLimit = 10;

QByteArray makeThumbnail(const QImage &image)
{
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.scaled(kThumbnailSize, kThumbnailSize, Qt::KeepAspectRatio, Qt::SmoothTransformation)
        .save(&buffer, "JPG", 85);
    return bytes;
}

QString normalizedPath(const QString &path)
{
    return QDir::toNativeSeparators(QFileInfo(path).absoluteFilePath());
}
} // namespace

AppDatabase::AppDatabase()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QDir().mkpath(dir);
    m_path = QDir(dir).filePath(QStringLiteral("history.db"));
}

AppDatabase::~AppDatabase()
{
    if (m_db.isValid()) {
        m_db.close();
        m_db = QSqlDatabase();
        QSqlDatabase::removeDatabase(kConnection);
    }
}

bool AppDatabase::exec(const QString &sql)
{
    QSqlQuery query(m_db);
    if (query.exec(sql))
        return true;
    m_error = query.lastError().text();
    return false;
}

bool AppDatabase::open()
{
    m_db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), kConnection);
    m_db.setDatabaseName(m_path);
    if (!m_db.open()) {
        m_error = m_db.lastError().text();
        return false;
    }

    // Tablolar yalnizca acilista bir kez olusturulur.
    const bool ok =
        exec(QStringLiteral("CREATE TABLE IF NOT EXISTS images ("
                            " id INTEGER PRIMARY KEY AUTOINCREMENT,"
                            " name TEXT NOT NULL,"
                            " path TEXT NOT NULL,"
                            " operations TEXT,"
                            " width INTEGER,"
                            " height INTEGER,"
                            " thumbnail BLOB,"
                            " date TEXT NOT NULL)"))
        && exec(QStringLiteral("CREATE TABLE IF NOT EXISTS recent ("
                               " path TEXT PRIMARY KEY,"
                               " opened_at TEXT NOT NULL)"))
        && exec(QStringLiteral("CREATE TABLE IF NOT EXISTS settings ("
                               " key TEXT PRIMARY KEY,"
                               " value BLOB)"));
    if (!ok)
        m_db.close();
    return ok;
}

bool AppDatabase::addSavedImage(const QString &filePath, const QStringList &operations, const QImage &image)
{
    if (!m_db.isOpen()) {
        m_error = QStringLiteral("Database is not open.");
        return false;
    }

    QSqlQuery query(m_db);
    query.prepare(QStringLiteral(
        "INSERT INTO images (name, path, operations, width, height, thumbnail, date)"
        " VALUES (?, ?, ?, ?, ?, ?, ?)"));
    query.addBindValue(QFileInfo(filePath).fileName());
    query.addBindValue(normalizedPath(filePath));
    query.addBindValue(operations.join(QStringLiteral(", ")));
    query.addBindValue(image.width());
    query.addBindValue(image.height());
    query.addBindValue(makeThumbnail(image));
    query.addBindValue(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")));

    if (!query.exec()) {
        m_error = query.lastError().text();
        return false;
    }
    return true;
}

QList<AppDatabase::SavedImage> AppDatabase::savedImages(int limit) const
{
    QList<SavedImage> result;
    if (!m_db.isOpen())
        return result;

    QSqlQuery query(m_db);
    query.setForwardOnly(true);
    query.prepare(QStringLiteral(
        "SELECT id, name, path, operations, width, height, thumbnail, date"
        " FROM images ORDER BY id DESC LIMIT ?"));
    query.addBindValue(limit);
    if (!query.exec()) {
        m_error = query.lastError().text();
        return result;
    }

    while (query.next()) {
        SavedImage item;
        item.id = query.value(0).toLongLong();
        item.name = query.value(1).toString();
        item.path = query.value(2).toString();
        item.operations = query.value(3).toString();
        item.size = QSize(query.value(4).toInt(), query.value(5).toInt());
        item.thumbnail.loadFromData(query.value(6).toByteArray(), "JPG");
        item.date = query.value(7).toString();
        result.append(std::move(item));
    }
    return result;
}

bool AppDatabase::removeSavedImage(qint64 id)
{
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral("DELETE FROM images WHERE id = ?"));
    query.addBindValue(id);
    if (query.exec())
        return true;
    m_error = query.lastError().text();
    return false;
}

bool AppDatabase::clearSavedImages()
{
    // VACUUM: silinen onizlemelerin kapladigi alan diske geri verilir.
    return exec(QStringLiteral("DELETE FROM images")) && exec(QStringLiteral("VACUUM"));
}

void AppDatabase::addRecentFile(const QString &filePath)
{
    if (!m_db.isOpen())
        return;
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral("INSERT OR REPLACE INTO recent (path, opened_at) VALUES (?, ?)"));
    query.addBindValue(normalizedPath(filePath));
    query.addBindValue(QDateTime::currentDateTime().toString(Qt::ISODateWithMs));
    query.exec();

    // Liste sinirli tutulur; eski kayitlar silinir.
    query.prepare(QStringLiteral(
        "DELETE FROM recent WHERE path NOT IN"
        " (SELECT path FROM recent ORDER BY opened_at DESC LIMIT ?)"));
    query.addBindValue(kRecentLimit);
    query.exec();
}

void AppDatabase::removeRecentFile(const QString &filePath)
{
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral("DELETE FROM recent WHERE path = ?"));
    query.addBindValue(normalizedPath(filePath));
    query.exec();
}

QStringList AppDatabase::recentFiles(int limit) const
{
    QStringList files;
    if (!m_db.isOpen())
        return files;
    QSqlQuery query(m_db);
    query.setForwardOnly(true);
    query.prepare(QStringLiteral("SELECT path FROM recent ORDER BY opened_at DESC LIMIT ?"));
    query.addBindValue(limit);
    if (query.exec()) {
        while (query.next())
            files << query.value(0).toString();
    }
    return files;
}

void AppDatabase::clearRecentFiles()
{
    exec(QStringLiteral("DELETE FROM recent"));
}

QVariant AppDatabase::value(const QString &key, const QVariant &fallback) const
{
    if (!m_db.isOpen())
        return fallback;
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral("SELECT value FROM settings WHERE key = ?"));
    query.addBindValue(key);
    if (query.exec() && query.next())
        return query.value(0);
    return fallback;
}

void AppDatabase::setValue(const QString &key, const QVariant &value)
{
    if (!m_db.isOpen())
        return;
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral("INSERT OR REPLACE INTO settings (key, value) VALUES (?, ?)"));
    query.addBindValue(key);
    query.addBindValue(value);
    query.exec();
}
