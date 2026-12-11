#pragma once
/// 只在主线程显式选择 GUI 后构造 QApplication；返回后调用者决定回菜单还是退出。
int runGui(int argc,char** argv);
