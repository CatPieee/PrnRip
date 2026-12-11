#pragma once
#include <QMainWindow>
#include <QImage>
#include <QFutureWatcher>
#include <array>

class QLineEdit; class QSpinBox; class QDoubleSpinBox; class QComboBox;
class QLabel; class QPushButton; class QPlainTextEdit; class QProgressBar;
class QCheckBox; class QProcess; class QTabWidget; class PictureView;

/// GUI 只整理参数、异步启动已有 CLI 并读回真实 PRN；计算约定不在界面层重复实现。
class RipWindow : public QMainWindow {
public:
    explicit RipWindow(QString backendExecutable={});
    ~RipWindow() override;
protected:
    void closeEvent(QCloseEvent* event) override;
private:
    struct Preview {
        QImage source;
        std::array<QImage,4> channels;
        QString info,error;
    };
    QLineEdit *input_,*sourceIcc_,*printerIcc_,*preset_,*mode_,*output_;
    QSpinBox *dpiX_,*dpiY_;
    QDoubleSpinBox *width_,*height_;
    QComboBox *intent_,*bpc_,*sourcePolicy_,*order_;
    QLabel *sourceInfo_,*resultInfo_,*status_;
    QPushButton *run_,*export_,*folder_;
    QPlainTextEdit* log_;
    QProgressBar* progress_;
    QTabWidget* tabs_;
    std::array<PictureView*,5> views_{};
    QCheckBox* inkPreview_;
    std::array<QImage,4> channelCodes_; ///< 缓存读回的灰度码图，切换仅改变调色板。
    QString resultSummary_;
    QWidget* settings_;
    QProcess* process_;
    QFutureWatcher<Preview> watcher_;
    QString completedDirectory_,runningDirectory_;
    QString backendExecutable_; ///< 默认当前产品本身；验收程序显式传入产品路径。
    bool busy_=false,previewingResult_=false;
    /// 只重绘已缓存的通道码图；keepView=true 时保留用户当前缩放和平移。
    void refreshChannelPreview(bool keepView=false);
    /// 将读图任务交给后台；完成回调根据 previewingResult_ 分发到源图或结果区。
    void loadSource();
    /// 快照本次控件参数，以独立 argv 启动自身 cmyk-prn；先清除上一作业的交付状态。
    void startRip();
    /// 子进程成功后才读回真实 PRN；失败时保留日志，但不启用另存旧结果。
    void finishProcess(int code);
    /// busy 同时管理参数锁定、按钮和不定进度条；不把未知耗时伪装成完成百分比。
    void setBusy(bool busy,const QString& text);
    /// 方案已指定 ICC/模式时锁定手动配置；单独指定模式时锁定墨序，避免冲突。
    void updateBindings();
    /// 复制完成作业的 PRN 到新路径，不覆盖目标；完整复现仍需保留作业目录。
    void exportPrn();
    void showError(const QString& text);
    /// 后台纯数据操作，不访问控件；源图与实际 RIP 使用同一个解码及白底合成入口。
    static Preview sourcePreview(const QString& path);
    /// 从实际文件解包并按 manifest 还原逻辑墨色；超出预览内存上限不撤销文件交付。
    static Preview resultPreview(const QString& directory);
};
