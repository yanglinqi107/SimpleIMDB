/**
 * @file main.cpp
 * @brief SimpleIMDB GUI Client 入口
 */

#include <QApplication>
#include <QTextCodec>
#include "mainwindow.h"

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName("SimpleIMDB GUI");

    // 设置字符编码为GBK（运行环境编码）
    QTextCodec::setCodecForTr(QTextCodec::codecForName("GBK"));
    QTextCodec::setCodecForCStrings(QTextCodec::codecForName("GBK"));
    QTextCodec::setCodecForLocale(QTextCodec::codecForName("GBK"));

    MainWindow win;
    win.show();

    return app.exec();
}
