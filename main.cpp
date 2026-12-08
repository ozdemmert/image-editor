#include "appdatabase.h"
#include "mainwindow.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QIcon>
#include <QLibraryInfo>
#include <QLocale>
#include <QTranslator>

namespace {
// Dil: kullanicinin secimi ("system", "en", "tr"); "system" ise Windows dili kullanilir.
void installTranslations(QApplication &app, const QString &choice)
{
    const QString language = choice == QLatin1String("system") ? QLocale::system().name().left(2) : choice;
    if (language != QLatin1String("tr"))
        return;

    auto *appTranslator = new QTranslator(&app);
    if (appTranslator->load(QStringLiteral(":/i18n/imageditor_tr.qm")))
        app.installTranslator(appTranslator);

    // Qt'nin kendi metinleri (Evet/Hayir dugmeleri vb.): once exe yanindaki, yoksa Qt kurulumundaki.
    auto *qtTranslator = new QTranslator(&app);
    const QString localDir = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("translations"));
    if (qtTranslator->load(QStringLiteral("qt_tr"), localDir) // windeployqt'nin birlestirdigi dosya
        || qtTranslator->load(QStringLiteral("qtbase_tr"), QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
        app.installTranslator(qtTranslator);
}
} // namespace

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("ImagEditor"));
    QApplication::setApplicationVersion(QStringLiteral(APP_VERSION));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/favicon.ico")));
    QApplication::setStyle(QStringLiteral("Fusion")); // stil sayfasi her Windows surumunde ayni gorunsun

    QFile style(QStringLiteral(":/style.qss"));
    if (style.open(QIODevice::ReadOnly))
        app.setStyleSheet(QString::fromUtf8(style.readAll()));

    AppDatabase db;
    db.open(); // hata olursa pencere durum cubugunda bildirir; uygulama yine calisir

    installTranslations(app, db.value(QStringLiteral("language"), QStringLiteral("system")).toString());

    MainWindow window(db);
    window.show();

    // Exe'ye dosya surukleyip birakilirsa ya da "Birlikte ac" ile acilirsa
    const QStringList args = QCoreApplication::arguments();
    if (args.size() > 1)
        QMetaObject::invokeMethod(&window, [&window, path = args.at(1)] { window.openFile(path); }, Qt::QueuedConnection);

    return app.exec();
}
