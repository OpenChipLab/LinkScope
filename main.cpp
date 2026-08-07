#include "mainwindow.h"

#include <QApplication>
#include <QTranslator>
#include <QLibraryInfo>
#include <QStringList>

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);

    //加载Qt标准对话框的中文翻译（QColorDialog的OK/Cancel/Pick Screen Color等）
    QStringList trPaths={
        QCoreApplication::applicationDirPath()+"/translations",
        QCoreApplication::applicationDirPath(),
        QLibraryInfo::path(QLibraryInfo::TranslationsPath)
    };
    QTranslator *qtBase=new QTranslator(&a);
    for(const QString &p:trPaths)
        if(qtBase->load("qtbase_zh_CN.qm",p)){ a.installTranslator(qtBase); break; }
    QTranslator *qtExt=new QTranslator(&a);
    for(const QString &p:trPaths)
        if(qtExt->load("qt_zh_CN.qm",p)){ a.installTranslator(qtExt); break; }

    MainWindow w;
    w.show();
    return a.exec();
}
