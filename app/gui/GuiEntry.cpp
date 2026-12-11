#include "RipWindow.h"
#include "GuiEntry.h"
#include <QApplication>
#include <QLibraryInfo>
#include <QTranslator>
#include <iostream>
int runGui(int argc,char** argv){
    QApplication app(argc,argv);
    // Qt 自带文件对话框的按钮/栏目使用官方简体中文翻译。
    // 发布包需包含 qtbase_zh_CN.qm；开发环境从 Qt 的标准翻译目录查找。
    QTranslator qtChinese;
    if(qtChinese.load("qtbase_zh_CN",QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
        app.installTranslator(&qtChinese);
    RipWindow window;window.show();
    std::cout<<"GUI opened. Close the window to finish GUI mode.\n"<<std::flush;
    return app.exec();
}
