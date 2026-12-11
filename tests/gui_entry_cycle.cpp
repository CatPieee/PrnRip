// 模拟主菜单反复打开/关闭窗口，核对 QApplication 生命周期能返回调用方。
#include "GuiEntry.h"
#include <QApplication>
#include <QWidget>
#include <QTimer>

static void closeWindowOnEventLoop(){
    QTimer::singleShot(0,[]{for(auto* window:QApplication::topLevelWidgets())window->close();});
}
Q_COREAPP_STARTUP_FUNCTION(closeWindowOnEventLoop)

int main(int,char** argv){
    for(int i=0;i<2;++i){char* guiArgv[]{argv[0],nullptr};if(runGui(1,guiArgv)!=0)return 1;}
    return 0;
}
