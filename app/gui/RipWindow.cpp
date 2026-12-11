#include "RipWindow.h"
#include "IccDescription.h"
#include "prnrip/image/ImageReader.h"
#include "prn_core/PrnReader.h"
#include <nlohmann/json.hpp>
#include <QtWidgets>
#include <QtConcurrent/QtConcurrentRun>
#include <QProcess>
#include <filesystem>
#include <fstream>
#include <algorithm>

namespace fs=std::filesystem;
namespace {
fs::path path(const QString& value){return fs::u8path(value.toUtf8().toStdString());}
QString message(const std::exception& e){return QString::fromUtf8(e.what());}
// 提前识别最容易混淆的 ICC/JSON 选择；完整 schema 校验仍由后台唯一实现负责。
QString jsonSelectionError(const QString& value,const QString& field){
    if(value.trimmed().isEmpty())return {};
    QFile file(value);
    if(!file.open(QIODevice::ReadOnly))return field+"：无法读取文件："+value;
    auto head=file.read(1024);
    if(head.size()>=40 && static_cast<unsigned char>(head[0])<9 && head.mid(36,4)=="acsp")
        return field+"需要 JSON 文件；当前选中的是 ICC 文件："+value+"。请将其放入“输出／打印机 CMYK ICC”栏，并将此 JSON 栏留空。";
    if(head.startsWith("\xef\xbb\xbf"))head.remove(0,3);
    if(head.trimmed().isEmpty() && file.atEnd())return field+"没有 JSON 内容："+value;
    return {};
}
}

/// 独立图像视图：滚轮缩放、拖动平移，双击恢复适合窗口；不改变底层设备码。
class PictureView : public QGraphicsView {
public:
    PictureView(){setScene(new QGraphicsScene(this));setDragMode(ScrollHandDrag);
        setBackgroundBrush(QColor("#e9edf2"));setTransformationAnchor(AnchorUnderMouse);}
    void image(const QImage& image,bool keepView=false){
        // 同尺寸切换调色板时复用图元，保留用户的缩放和平移。
        if(keepView && !scene()->items().isEmpty()){
            auto* item=static_cast<QGraphicsPixmapItem*>(scene()->items().first());
            item->setPixmap(QPixmap::fromImage(image));return;
        }
        scene()->clear();resetTransform();
        scene()->addPixmap(QPixmap::fromImage(image));scene()->setSceneRect(QRectF(image.rect()));fit();}
    void fit(){if(!scene()->items().isEmpty())fitInView(scene()->sceneRect(),Qt::KeepAspectRatio);}
protected:
    void wheelEvent(QWheelEvent* e) override {scale(e->angleDelta().y()>0?1.2:1/1.2,e->angleDelta().y()>0?1.2:1/1.2);e->accept();}
    void mouseDoubleClickEvent(QMouseEvent* e) override {fit();e->accept();}
    void resizeEvent(QResizeEvent* e) override {QGraphicsView::resizeEvent(e);fit();}
};

RipWindow::RipWindow(QString backendExecutable)
    :backendExecutable_(backendExecutable.isEmpty()?QCoreApplication::applicationFilePath():std::move(backendExecutable)){
    setWindowTitle("PrnRip — 彩色 RIP 演示");resize(1280,850);
    auto* central=new QWidget;setCentralWidget(central);auto* main=new QVBoxLayout(central);
    auto* title=new QLabel("彩色图像 → ICC 转换 → CMYK 分色 → 2bpp PRN");title->setStyleSheet("font-size:20px;font-weight:600;padding:8px");main->addWidget(title);
    auto* split=new QSplitter;main->addWidget(split,1);
    auto* scroll=new QScrollArea;scroll->setWidgetResizable(true);scroll->setMinimumWidth(410);
    settings_=new QWidget;auto* left=new QVBoxLayout(settings_);scroll->setWidget(settings_);split->addWidget(scroll);
    auto group=[&](const QString& name){auto* g=new QGroupBox(name);auto* f=new QFormLayout(g);f->setRowWrapPolicy(QFormLayout::WrapLongRows);left->addWidget(g);return f;};
    auto row=[&](QFormLayout* form,const QString& label,const char* id,bool directory=false){
        auto* holder=new QWidget;auto* layout=new QHBoxLayout(holder);layout->setContentsMargins(0,0,0,0);
        auto* edit=new QLineEdit;edit->setObjectName(id);edit->setMinimumWidth(80);edit->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);auto* browse=new QPushButton("…");browse->setFixedWidth(32);
        layout->addWidget(edit);layout->addWidget(browse);form->addRow(label,holder);
        connect(browse,&QPushButton::clicked,this,[=]{
            QString selected;
            if(directory){auto parent=QFileDialog::getExistingDirectory(this,"选择作业输出的父目录");
                if(!parent.isEmpty())selected=QDir(parent).filePath("rip-"+QDateTime::currentDateTime().toString("yyyyMMdd-hhmmss-zzz"));}
            else {
                const auto name=edit->objectName();QString filter;
                if(name=="presetPath" || name=="modePath")filter="JSON 配置文件 (*.json)";
                else if(name=="sourceIccPath" || name=="printerIccPath")filter="ICC 配置文件 (*.icc *.icm)";
                else filter="图像文件 (*.png *.bmp *.tif *.tiff *.jpg *.jpeg *.jpe)";
                selected=QFileDialog::getOpenFileName(this,label,edit->text(),filter);
            }
            if(!selected.isEmpty()){edit->setText(selected);if(edit==input_)loadSource();}
        });return edit;
    };
    auto* input=group("1 · 输入图像");input_=row(input,"RGB 图像","inputPath");
    auto* inspect=new QPushButton("加载／查看图像信息");inspect->setObjectName("loadSource");input->addRow(inspect);
    sourceInfo_=new QLabel("支持 8 位 RGB：PNG / BMP / TIFF / JPEG；PNG / TIFF 的 RGBA 合成白底");sourceInfo_->setObjectName("sourceInfo");sourceInfo_->setWordWrap(true);input->addRow(sourceInfo_);
    // 源 ICC 解释输入图像，随图像放在一起；输出 ICC 和 RIP 模式单独组织。
    sourceIcc_=row(input,"指定源 ICC（可选）","sourceIccPath");
    sourcePolicy_=new QComboBox;sourcePolicy_->addItems({"要求图像内嵌 ICC","缺少 ICC 时按 sRGB 解释"});input->addRow("未指定源 ICC 时",sourcePolicy_);
    auto* color=group("2 · RIP 与输出设置");
    preset_=row(color,"作业方案 JSON（可选）","presetPath");
    preset_->setPlaceholderText("选 .json 方案；仅使用 ICC 时留空");
    preset_->setToolTip("这里选择引用模式和输出 ICC 的 JSON 方案，不直接选择 .icc 文件。仅指定打印机 ICC 时请留空，使用下方 ICC 栏。");
    printerIcc_=row(color,"输出／打印机 CMYK ICC","printerIccPath");printerIcc_->setText(QString::fromUtf8(PRNRIP_GUI_ICC));
    // 中文仅用于显示，itemData 保存 CLI 的稳定英文值，避免汉化改变 RIP 参数。
    intent_=new QComboBox;intent_->addItem("相对色度","relative");intent_->addItem("感知","perceptual");intent_->addItem("绝对色度","absolute");intent_->addItem("饱和度","saturation");color->addRow("颜色转换意图",intent_);
    bpc_=new QComboBox;bpc_->addItem("关闭","no");bpc_->addItem("开启","yes");color->addRow("黑点补偿",bpc_);
    mode_=row(color,"栅格模式 JSON（可选）","modePath");order_=new QComboBox;order_->addItems({"CMYK","KCMY","YKCM"});color->addRow("PRN 输出墨序",order_);
    auto* fixed=new QLabel("2bpp · ordered8x8 有序加网 · 恒等曲线");fixed->setWordWrap(true);color->addRow(fixed);
    auto* params=group("3 · 尺寸与分辨率");
    dpiX_=new QSpinBox;dpiY_=new QSpinBox;for(auto* s:{dpiX_,dpiY_}){s->setRange(1,100000);s->setValue(600);}params->addRow("横向 DPI",dpiX_);params->addRow("纵向 DPI",dpiY_);
    width_=new QDoubleSpinBox;height_=new QDoubleSpinBox;
    for(auto* s:{width_,height_}){s->setDecimals(4);s->setRange(0,100000);s->setSpecialValueText("保持原图像素网格");s->setSuffix(" mm");}
    params->addRow("目标宽度",width_);params->addRow("目标高度",height_);
    auto* geometryNote=new QLabel("同时设置毫米宽高才会重采样；仅修改 DPI 时保持原图像素网格。");geometryNote->setWordWrap(true);params->addRow(geometryNote);
    auto* delivery=group("4 · 输出与交付");output_=row(delivery,"新作业输出目录","outputPath",true);
    output_->setText(QDir::current().filePath("out/gui-"+QDateTime::currentDateTime().toString("yyyyMMdd-hhmmss")));
    auto* note=new QLabel("输出目录必须为新目录，且父目录已经存在。\n方案提供输出 ICC 和栅格模式；源 ICC 仍按本次图像指定。");note->setWordWrap(true);delivery->addRow(note);left->addStretch();
    auto* right=new QWidget;auto* preview=new QVBoxLayout(right);split->addWidget(right);split->setStretchFactor(1,1);
    tabs_=new QTabWidget;preview->addWidget(tabs_,1);
    const QStringList names={"原图","C 青色 · 原始码","M 品红 · 原始码","Y 黄色 · 原始码","K 黑色 · 原始码"};
    for(int i=0;i<5;++i){views_[i]=new PictureView;tabs_->addTab(views_[i],names[i]);}
    inkPreview_=new QCheckBox("白底墨色预览（仅 C/M/Y/K 通道）");inkPreview_->setObjectName("inkPreview");
    inkPreview_->setToolTip("按原始码大小从白色渐变到对应墨色；不使用 ICC 预测布面颜色，不改变 RIP 或导出文件。");preview->addWidget(inkPreview_);
    resultSummary_="预览从实际导出的 PRN 文件解码。";
    resultInfo_=new QLabel;resultInfo_->setWordWrap(true);preview->addWidget(resultInfo_);
    connect(inkPreview_,&QCheckBox::toggled,this,[this]{refreshChannelPreview(true);});
    refreshChannelPreview();
    auto* actions=new QHBoxLayout;main->addLayout(actions);
    run_=new QPushButton("执行 RIP／导出作业");run_->setObjectName("runRip");actions->addWidget(run_);
    export_=new QPushButton("另存 PRN 文件…");export_->setObjectName("exportPrn");export_->setEnabled(false);actions->addWidget(export_);
    folder_=new QPushButton("打开结果目录");folder_->setEnabled(false);actions->addWidget(folder_);
    status_=new QLabel("就绪");status_->setObjectName("jobStatus");actions->addWidget(status_,1);
    progress_=new QProgressBar;progress_->setRange(0,1);progress_->setValue(0);progress_->setMaximumWidth(150);actions->addWidget(progress_);
    log_=new QPlainTextEdit;log_->setReadOnly(true);log_->setPlaceholderText("运行日志：后台原始诊断保留英文，便于排查问题。");log_->setMaximumHeight(130);main->addWidget(log_);
    process_=new QProcess(this);process_->setProcessChannelMode(QProcess::MergedChannels);
    resultInfo_->setMinimumHeight(86);
    split->setSizes({460,800});
    for(int i=0;i<5;++i)views_[i]->setObjectName(i==0?"sourceView":QString("channel%1").arg(QChar("CMYK"[i-1])));
    connect(input_,&QLineEdit::textChanged,this,[this]{views_[0]->image(QImage());sourceInfo_->setText("请点击“加载／查看图像信息”刷新原图预览。");});
    connect(inspect,&QPushButton::clicked,this,&RipWindow::loadSource);
    connect(run_,&QPushButton::clicked,this,&RipWindow::startRip);
    connect(export_,&QPushButton::clicked,this,&RipWindow::exportPrn);
    connect(folder_,&QPushButton::clicked,this,[this]{QDesktopServices::openUrl(QUrl::fromLocalFile(completedDirectory_));});
    connect(preset_,&QLineEdit::textChanged,this,&RipWindow::updateBindings);connect(mode_,&QLineEdit::textChanged,this,&RipWindow::updateBindings);
    connect(process_,&QProcess::readyReadStandardOutput,this,[this]{log_->appendPlainText(QString::fromUtf8(process_->readAllStandardOutput()));});
    connect(process_,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),this,[this](int code,QProcess::ExitStatus s){finishProcess(s==QProcess::NormalExit?code:-1);});
    connect(process_,&QProcess::errorOccurred,this,[this](QProcess::ProcessError e){if(e==QProcess::FailedToStart){setBusy(false,"失败");showError(process_->errorString());}});
    connect(&watcher_,&QFutureWatcher<Preview>::finished,this,[this]{
        const auto result=watcher_.result();
        if(previewingResult_){
            if(result.error.isEmpty()){channelCodes_=result.channels;tabs_->setCurrentIndex(1);}
            resultSummary_=result.info+(result.error.isEmpty()?"":"\n暂时无法预览："+result.error);
            refreshChannelPreview();
            setBusy(false,"已完成");export_->setEnabled(true);folder_->setEnabled(true);
        }else{if(result.error.isEmpty()){views_[0]->image(result.source);sourceInfo_->setText(result.info);tabs_->setCurrentIndex(0);}
            else showError(result.error);setBusy(false,result.error.isEmpty()?"就绪":"失败");}
    });
}
RipWindow::~RipWindow(){watcher_.waitForFinished();}
// 两种显示共用同一份 PRN 码图。白底墨色按 sRGB 数值线性插值，属于数据示意，
// 不是实际墨水的光谱混合，也不把 raw 码大小当作已校准的滴量。
void RipWindow::refreshChannelPreview(bool keepView){
    const bool ink=inkPreview_->isChecked();
    const std::array<QColor,4> colors={QColor(0,255,255),QColor(255,0,255),QColor(255,255,0),QColor(0,0,0)};
    const QStringList names={"C 青色","M 品红","Y 黄色","K 黑色"};
    for(int c=0;c<4;++c){
        tabs_->setTabText(c+1,names[c]+(ink?" · 白底墨色":" · 原始码"));
        const auto& codes=channelCodes_[c];if(codes.isNull())continue;
        if(!ink){views_[c+1]->image(codes,keepView);continue;}
        // 灰度缓存已经是 raw/maxCode × 255；用索引调色板避免重复处理每个像素。
        QImage display(codes.constBits(),codes.width(),codes.height(),codes.bytesPerLine(),QImage::Format_Indexed8);
        QList<QRgb> palette;palette.reserve(256);
        for(int v=0;v<256;++v)palette.append(qRgb(
            255-(255-colors[c].red())*v/255,
            255-(255-colors[c].green())*v/255,
            255-(255-colors[c].blue())*v/255));
        display.setColorTable(palette);views_[c+1]->image(display,keepView);
    }
    resultInfo_->setText(resultSummary_+"\n"+(ink
        ?"白底墨色示意：码 0 为白色，最大码为对应 C/M/Y/K 墨色，中间码按比例过渡。"
        :"原始码灰度：0/1/2/3 显示为亮度 0/85/170/255。")
        +"\n仅表示码值分布，不是 ICC 软打样或实际墨量预测。按设备像素显示，横纵 DPI 不同时不代表物理比例。");
}
void RipWindow::updateBindings(){const bool preset=!preset_->text().trimmed().isEmpty();printerIcc_->parentWidget()->setEnabled(!preset);mode_->parentWidget()->setEnabled(!preset);order_->setEnabled(!preset&&mode_->text().trimmed().isEmpty());}
void RipWindow::setBusy(bool busy,const QString& text){busy_=busy;settings_->setEnabled(!busy);run_->setEnabled(!busy);status_->setText(text);progress_->setRange(0,busy?0:1);progress_->setValue(busy?0:1);if(!busy)updateBindings();}
void RipWindow::showError(const QString& text){log_->appendPlainText("错误："+text);}
void RipWindow::closeEvent(QCloseEvent* e){if(busy_){showError("任务正在执行，请等待任务结束后再关闭窗口。");e->ignore();}else QMainWindow::closeEvent(e);}
void RipWindow::loadSource(){if(busy_)return;previewingResult_=false;const auto file=input_->text();setBusy(true,"正在读取图像…");watcher_.setFuture(QtConcurrent::run([file]{return sourcePreview(file);}));}
RipWindow::Preview RipWindow::sourcePreview(const QString& file){
    Preview r;try{const auto src=prnrip::readImage(path(file),prnrip::ImageReadMode::rgbOnly);
        const QImage view(src.pixels.data,src.pixels.cols,src.pixels.rows,static_cast<qsizetype>(src.pixels.step),QImage::Format_RGB888);
        r.source=view.scaled(1600,1600,Qt::KeepAspectRatio,Qt::SmoothTransformation).copy();
        r.info=QString("%1 × %2 像素 · RGB8%6\n源 DPI：%3 × %4（仅为文件元数据）\n内嵌 ICC：%5\n原图预览直接显示解码 RGB 值，未进行软打样。")
            .arg(src.pixels.cols).arg(src.pixels.rows).arg(src.metadata.dpiX?QString::number(*src.metadata.dpiX):"未知")
            .arg(src.metadata.dpiY?QString::number(*src.metadata.dpiY):"未知").arg(describeEmbeddedIcc(src.metadata.iccProfile))
            .arg(src.metadata.alphaCompositedOnWhite?"（透明度已合成白底）":"");
    }catch(const std::exception& e){r.error=message(e);}return r;
}
void RipWindow::startRip(){
    if(busy_)return;
    completedDirectory_.clear();export_->setEnabled(false);folder_->setEnabled(false);
    channelCodes_={};
    for(int i=1;i<5;++i)views_[i]->image(QImage());
    resultSummary_="等待新作业。";refreshChannelPreview();log_->clear();
    if(input_->text().trimmed().isEmpty()||output_->text().trimmed().isEmpty()){showError("请选择输入图像，并指定一个新的作业输出目录。");status_->setText("失败");return;}
    if((width_->value()>0)!=(height_->value()>0)){showError("请同时设置毫米宽度和高度，或将两项都设为零以保持原图网格。");status_->setText("失败");return;}
    const auto configError=!preset_->text().trimmed().isEmpty()
        ?jsonSelectionError(preset_->text(),"作业方案 JSON")
        :jsonSelectionError(mode_->text(),"栅格模式 JSON");
    if(!configError.isEmpty()){showError(configError);status_->setText("失败");return;}
    QStringList args={"cmyk-prn",input_->text(),output_->text(),"--dpi-x",QString::number(dpiX_->value()),"--dpi-y",QString::number(dpiY_->value()),"--intent",intent_->currentData().toString(),"--bpc",bpc_->currentData().toString()};
    if(!preset_->text().trimmed().isEmpty())args<<"--preset"<<preset_->text();
    else{args<<"--printer-icc"<<printerIcc_->text();if(!mode_->text().trimmed().isEmpty())args<<"--mode-file"<<mode_->text();else args<<"--output-order"<<order_->currentText();}
    if(!sourceIcc_->text().trimmed().isEmpty())args<<"--source-icc"<<sourceIcc_->text();else args<<"--assume-srgb"<<(sourcePolicy_->currentIndex()==1?"yes":"no");
    if(width_->value()>0)args<<"--width-mm"<<QString::number(width_->value(),'f',4)<<"--height-mm"<<QString::number(height_->value(),'f',4);
    runningDirectory_=QFileInfo(output_->text()).absoluteFilePath();setBusy(true,"正在执行 RIP…");
    log_->appendPlainText("正在运行 PrnRip 流水线。输出目录："+runningDirectory_);
    // 调用自身的明确计算子命令；子进程不进入菜单，也不构造 QApplication。
    process_->start(backendExecutable_,args); // 独立 argv，不拼接 shell；中文/空格路径原样传入。
}
void RipWindow::finishProcess(int code){
    if(code!=0){setBusy(false,"失败");showError("RIP 执行失败，请查看后台日志；重试时请选择新的输出目录。");return;}
    completedDirectory_=runningDirectory_;previewingResult_=true;const auto directory=completedDirectory_;
    setBusy(true,"正在读取已导出的 PRN…");watcher_.setFuture(QtConcurrent::run([directory]{return resultPreview(directory);}));
}
RipWindow::Preview RipWindow::resultPreview(const QString& directory){
    Preview r;try{
        std::ifstream manifest(path(QDir(directory).filePath("manifest.json")));const auto m=nlohmann::json::parse(manifest);
        const auto order=m.at("output_ink_order").get<std::vector<std::string>>();
        prn::PrnReader reader;prn::PrnStatus status;
        if(!reader.open(path(QDir(directory).filePath("output.prn")).string(),2,status))throw std::runtime_error(status.message);
        const auto& h=reader.header();
        r.info=QString("已导出 PRN：%1 × %2 像素 · %3 × %4 DPI · %5 通道 · 2bpp\n%6")
            .arg(h.width).arg(h.height).arg(h.xDpi).arg(h.yDpi).arg(h.colors).arg(directory);
        if(h.colors!=4||order.size()!=4)throw std::runtime_error("预览需要四通道输出，并在 manifest 中记录实际墨序");
        // 预览单独限内存，完整导出不受此限制；失败仍可打开和导出已成功的作业。
        if(std::uint64_t(h.width)*h.height>16000000)throw std::runtime_error("PRN 已成功导出；当前界面仅预览不超过 1600 万像素的完整图像");
        std::vector<cv::Mat> planes;if(!reader.readAll(planes,status))throw std::runtime_error(status.message);
        for(int c=0;c<4;++c){const auto it=std::find(order.begin(),order.end(),std::string(1,"CMYK"[c]));
            if(it==order.end())throw std::runtime_error("manifest 中缺少逻辑墨色信息");
            const auto& raw=planes[std::distance(order.begin(),it)];QImage image(raw.cols,raw.rows,QImage::Format_Grayscale8);
            for(int y=0;y<raw.rows;++y){const auto* src=raw.ptr<unsigned char>(y);auto* dst=image.scanLine(y);for(int x=0;x<raw.cols;++x)dst[x]=src[x]*85;}
            r.channels[c]=std::move(image);
        }
    }catch(const std::exception& e){r.error=message(e);}return r;
}
void RipWindow::exportPrn(){
    if(completedDirectory_.isEmpty())return;
    const auto file=QFileDialog::getSaveFileName(this,"另存 PRN 文件",QDir::home().filePath("output.prn"),"PRN 文件 (*.prn)");
    if(file.isEmpty())return;
    if(!QFile::copy(QDir(completedDirectory_).filePath("output.prn"),file))showError("无法复制 PRN，请选择新的文件路径；现有文件不会被覆盖。");
    else log_->appendPlainText("PRN 已另存至："+file+"。建议保留完整作业目录，以保存墨序、ICC 和复现所需的配置。");
}
