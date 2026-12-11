#include "RipWindow.h"
#include "IccDescription.h"
#include <lcms2.h>
#include <QBuffer>
#include <QCheckBox>
#include <QtTest>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>
#include <QProcess>
#include <QTemporaryDir>
#include <QFile>
#include <QFileDialog>
#include <QGraphicsView>
#include <QGraphicsPixmapItem>
#include <QPlainTextEdit>
#include <QTranslator>
#include <QLibraryInfo>

class GuiAcceptance : public QObject {
    Q_OBJECT
    QTranslator qtChinese_;
private slots:
    void initTestCase(){QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
        if(qtChinese_.load("qtbase_zh_CN",QLibraryInfo::path(QLibraryInfo::TranslationsPath)))QApplication::installTranslator(&qtChinese_);}
    void realJob_data(){QTest::addColumn<bool>("usePreset");QTest::newRow("json-preset")<<true;QTest::newRow("manual-icc-no-json")<<false;}
    void realJob(){
        QFETCH(bool,usePreset);
        QTemporaryDir temp;QVERIFY(temp.isValid());RipWindow window(QString::fromUtf8(PRNRIP_GUI_CLI));window.show();
        auto set=[&](const char* id,QString value){window.findChild<QLineEdit*>(id)->setText(value);};
        const QString resource=QString::fromUtf8(PRNRIP_TEST_RESOURCE);
        set("inputPath",resource+"/LenaRGB.bmp");set("sourceIccPath",resource+"/icc/srgb.icc");
        if(usePreset)set("presetPath",resource+"/presets/generic-kcmy2.json");
        set("outputPath",temp.path()+"/gui");
        window.findChild<QPushButton*>("loadSource")->click();
        QTRY_COMPARE_WITH_TIMEOUT(window.findChild<QLabel*>("jobStatus")->text(),QString("就绪"),30000);
        window.findChild<QPushButton*>("runRip")->click();
        QTRY_COMPARE_WITH_TIMEOUT(window.findChild<QLabel*>("jobStatus")->text(),QString("已完成"),30000);
        QStringList args={"cmyk-prn",resource+"/LenaRGB.bmp",temp.path()+"/cli","--source-icc",resource+"/icc/srgb.icc","--dpi-x","600","--dpi-y","600"};
        if(usePreset)args<<"--preset"<<resource+"/presets/generic-kcmy2.json";
        else args<<"--printer-icc"<<resource+"/icc/cmyk.icc";
        QProcess cli;cli.start(QString::fromUtf8(PRNRIP_GUI_CLI),args);
        QVERIFY(cli.waitForFinished(30000));QCOMPARE(cli.exitCode(),0);
        QFile gui(temp.path()+"/gui/output.prn"),reference(temp.path()+"/cli/output.prn");QVERIFY(gui.open(QIODevice::ReadOnly));QVERIFY(reference.open(QIODevice::ReadOnly));QCOMPARE(gui.readAll(),reference.readAll());
        for(const auto c:QString("CMYK")){
            const auto* view=window.findChild<QGraphicsView*>(QString("channel%1").arg(c));QVERIFY(view);QCOMPARE(view->scene()->items().size(),1);
            const auto* item=dynamic_cast<QGraphicsPixmapItem*>(view->scene()->items().first());QVERIFY(item);
            const QImage expected(temp.path()+"/cli/"+c+"-codes.png");
            QCOMPARE(item->pixmap().toImage().convertToFormat(QImage::Format_RGB32),expected.convertToFormat(QImage::Format_RGB32));
        }
        auto* ink=window.findChild<QCheckBox*>("inkPreview");QVERIFY(ink);QVERIFY(!ink->isChecked());
        const auto* sourceView=window.findChild<QGraphicsView*>("sourceView");
        const auto sourceBefore=static_cast<QGraphicsPixmapItem*>(sourceView->scene()->items().first())->pixmap().toImage();
        auto* cyanView=window.findChild<QGraphicsView*>("channelC");cyanView->scale(1.7,1.7);const auto zoom=cyanView->transform();
        // 按真实 CLI 码图独立计算每个输出像素，覆盖默认与 KCMY 槽位；切回必须完全复原。
        ink->setChecked(true);std::array<bool,4> seen{};
        for(int c=0;c<4;++c){
            const auto channel=QChar("CMYK"[c]);
            const auto* view=window.findChild<QGraphicsView*>(QString("channel%1").arg(channel));
            const auto actual=static_cast<QGraphicsPixmapItem*>(view->scene()->items().first())->pixmap().toImage();
            const QImage codes(temp.path()+"/cli/"+channel+"-codes.png");QCOMPARE(actual.size(),codes.size());
            for(int y=0;y<codes.height();++y)for(int x=0;x<codes.width();++x){
                const auto v=qRed(codes.pixel(x,y));seen[v/85]=true;
                const auto expected=c==0?qRgb(255-v,255,255):c==1?qRgb(255,255-v,255):c==2?qRgb(255,255,255-v):qRgb(255-v,255-v,255-v);
                QCOMPARE(actual.pixel(x,y),expected);
            }
        }
        for(const auto found:seen)QVERIFY(found);
        QCOMPARE(cyanView->transform(),zoom);
        QCOMPARE(static_cast<QGraphicsPixmapItem*>(sourceView->scene()->items().first())->pixmap().toImage(),sourceBefore);
        QDir().mkpath(QString::fromUtf8(PRNRIP_TEST_SCREENSHOT_DIR));
        QVERIFY(window.grab().save(QString::fromUtf8(PRNRIP_TEST_SCREENSHOT_DIR)+"/window-ink.png"));
        ink->setChecked(false);QCOMPARE(cyanView->transform(),zoom);
        for(const auto c:QString("CMYK")){
            const auto* view=window.findChild<QGraphicsView*>(QString("channel%1").arg(c));
            const auto actual=static_cast<QGraphicsPixmapItem*>(view->scene()->items().first())->pixmap().toImage();
            QCOMPARE(actual.convertToFormat(QImage::Format_RGB32),QImage(temp.path()+"/cli/"+c+"-codes.png").convertToFormat(QImage::Format_RGB32));
        }
        const auto copy=temp.path()+"/shared.prn";
        QTimer::singleShot(100,&window,[&]{for(auto* w:QApplication::topLevelWidgets())if(auto* d=qobject_cast<QFileDialog*>(w)){
            d->setDirectory(QFileInfo(copy).absolutePath());d->selectFile(QFileInfo(copy).fileName());
            if(auto* name=d->findChild<QLineEdit*>("fileNameEdit"))name->setText(QFileInfo(copy).fileName());
            QMetaObject::invokeMethod(d,"accept",Qt::DirectConnection);}});
        QTimer::singleShot(4000,&window,[]{if(auto* modal=QApplication::activeModalWidget())modal->close();});
        window.findChild<QPushButton*>("exportPrn")->click();QFile exported(copy);QVERIFY2(exported.open(QIODevice::ReadOnly),qPrintable(window.findChild<QPlainTextEdit*>()->toPlainText()));reference.seek(0);QCOMPARE(exported.readAll(),reference.readAll());
        QDir().mkpath(QString::fromUtf8(PRNRIP_TEST_SCREENSHOT_DIR));
        QVERIFY(window.grab().save(QString::fromUtf8(PRNRIP_TEST_SCREENSHOT_DIR)+"/window.png"));
    }
    void rgbaSourcePreview(){
        QTemporaryDir temp;QImage rgba(3,1,QImage::Format_RGBA8888);
        rgba.setPixelColor(0,0,QColor(255,0,0,0));rgba.setPixelColor(1,0,QColor(0,0,255,128));rgba.setPixelColor(2,0,QColor(0,255,0,255));
        const auto file=temp.path()+"/alpha.png";QVERIFY(rgba.save(file));
        RipWindow window(QString::fromUtf8(PRNRIP_GUI_CLI));window.findChild<QLineEdit*>("inputPath")->setText(file);
        window.findChild<QPushButton*>("loadSource")->click();
        QTRY_COMPARE_WITH_TIMEOUT(window.findChild<QLabel*>("jobStatus")->text(),QString("就绪"),30000);
        QVERIFY(window.findChild<QLabel*>("sourceInfo")->text().contains("透明度已合成白底"));
        const auto* view=window.findChild<QGraphicsView*>("sourceView");
        const auto image=static_cast<QGraphicsPixmapItem*>(view->scene()->items().first())->pixmap().toImage();
        // 预览可能放大到 1600 边，检查各像素中心，避免缩略插值影响边缘。
        QCOMPARE(image.pixelColor(image.width()/6,image.height()/2),QColor(255,255,255));
        QCOMPARE(image.pixelColor(image.width()/2,image.height()/2),QColor(127,127,255));
        QCOMPARE(image.pixelColor(image.width()*5/6,image.height()/2),QColor(0,255,0));
    }
    void rejection(){QTemporaryDir temp;RipWindow window(QString::fromUtf8(PRNRIP_GUI_CLI));
        window.findChild<QLineEdit*>("inputPath")->setText("missing.png");window.findChild<QLineEdit*>("outputPath")->setText(temp.path()+"/bad");
        window.findChild<QPushButton*>("runRip")->click();QTRY_COMPARE_WITH_TIMEOUT(window.findChild<QLabel*>("jobStatus")->text(),QString("失败"),30000);
        QVERIFY(!QFile::exists(temp.path()+"/bad"));}
    void iccInJsonField(){QTemporaryDir temp;RipWindow window(QString::fromUtf8(PRNRIP_GUI_CLI));
        const auto resource=QString::fromUtf8(PRNRIP_TEST_RESOURCE);
        window.findChild<QLineEdit*>("inputPath")->setText(resource+"/LenaRGB.bmp");
        window.findChild<QLineEdit*>("presetPath")->setText(resource+"/icc/cmyk.icc");
        window.findChild<QLineEdit*>("outputPath")->setText(temp.path()+"/bad");
        window.findChild<QPushButton*>("runRip")->click();
        QCOMPARE(window.findChild<QLabel*>("jobStatus")->text(),QString("失败"));
        const auto log=window.findChild<QPlainTextEdit*>()->toPlainText();
        QVERIFY(log.contains("JSON"));QVERIFY(log.contains("cmyk.icc"));QVERIFY(log.contains("输出／打印机 CMYK ICC"));
        QVERIFY(!QFile::exists(temp.path()+"/bad"));}
    void embeddedIccNames(){
        QCOMPARE(describeEmbeddedIcc({}),QString("无"));
        QVERIFY(describeEmbeddedIcc(std::vector<std::uint8_t>(128,0)).contains("无法解析"));
        const auto resource=QString::fromUtf8(PRNRIP_TEST_RESOURCE);
        QFile srgb(resource+"/icc/srgb.icc");QVERIFY(srgb.open(QIODevice::ReadOnly));const auto original=srgb.readAll();
        QVERIFY(describeEmbeddedIcc({original.begin(),original.end()}).contains("sRGB"));
        // 只改合成 profile 的描述标签，验证名称来自标签而非数学特征；不是 Adobe RGB 色彩参考。
        for(const auto& name:QStringList{"Adobe RGB (1998)","自定义测试色彩",QString()}){
            auto profile=cmsCreate_sRGBProfile();QVERIFY(profile);
            if(name.isEmpty()){QVERIFY(cmsWriteTag(profile,cmsSigProfileDescriptionTag,nullptr));}
            else{auto* mlu=cmsMLUalloc(nullptr,1);QVERIFY(mlu);const auto wide=name.toStdWString();
                QVERIFY(cmsMLUsetWide(mlu,"en","US",wide.c_str()));QVERIFY(cmsWriteTag(profile,cmsSigProfileDescriptionTag,mlu));cmsMLUfree(mlu);}
            cmsUInt32Number size=0;QVERIFY(cmsSaveProfileToMem(profile,nullptr,&size));
            std::vector<std::uint8_t> bytes(size);QVERIFY(cmsSaveProfileToMem(profile,bytes.data(),&size));cmsCloseProfile(profile);
            const auto description=describeEmbeddedIcc(bytes);
            if(name.isEmpty()){QVERIFY(description.contains("未提供"));continue;}
            QVERIFY(description.contains(name));
            // 把同一 ICC 字节写进真实 PNG iCCP，再经项目解码器和后台 GUI 读取。
            QImage image(3,2,QImage::Format_RGB888);image.fill(Qt::red);QByteArray png;QBuffer buffer(&png);QVERIFY(buffer.open(QIODevice::WriteOnly));QVERIFY(image.save(&buffer,"PNG"));
            QByteArray payload("embedded",8);payload+='\0';payload+='\0';
            payload+=qCompress(QByteArray(reinterpret_cast<const char*>(bytes.data()),bytes.size())).mid(4);
            auto u32=[](quint32 v){QByteArray b;for(int i=3;i>=0;--i)b+=char((v>>(8*i))&255);return b;};
            const auto data=QByteArray("iCCP")+payload;quint32 crc=0xffffffff;
            for(const auto b:data){crc^=static_cast<unsigned char>(b);for(int i=0;i<8;++i)crc=(crc>>1)^((crc&1)?0xedb88320u:0);}
            png.insert(33,u32(payload.size())+data+u32(crc^0xffffffff));
            QTemporaryDir temp;QFile file(temp.path()+"/embedded.png");QVERIFY(file.open(QIODevice::WriteOnly));QCOMPARE(file.write(png),png.size());file.close();
            RipWindow window(QString::fromUtf8(PRNRIP_GUI_CLI));window.findChild<QLineEdit*>("inputPath")->setText(file.fileName());
            window.findChild<QPushButton*>("loadSource")->click();QTRY_COMPARE_WITH_TIMEOUT(window.findChild<QLabel*>("jobStatus")->text(),QString("就绪"),30000);
            QVERIFY(window.findChild<QLabel*>("sourceInfo")->text().contains(name));
            QByteArray jpeg;QBuffer jpegBuffer(&jpeg);QVERIFY(jpegBuffer.open(QIODevice::WriteOnly));QVERIFY(image.save(&jpegBuffer,"JPEG"));
            QByteArray app2("ICC_PROFILE",12);app2+=char(1);app2+=char(1);
            app2+=QByteArray(reinterpret_cast<const char*>(bytes.data()),bytes.size());
            QByteArray marker;marker+=char(0xff);marker+=char(0xe2);marker+=char((app2.size()+2)>>8);marker+=char((app2.size()+2)&255);marker+=app2;
            jpeg.insert(2,marker);QFile jpg(temp.path()+"/embedded.jpg");QVERIFY(jpg.open(QIODevice::WriteOnly));QCOMPARE(jpg.write(jpeg),jpeg.size());jpg.close();
            window.findChild<QLineEdit*>("inputPath")->setText(jpg.fileName());window.findChild<QPushButton*>("loadSource")->click();
            QTRY_COMPARE_WITH_TIMEOUT(window.findChild<QLabel*>("jobStatus")->text(),QString("就绪"),30000);
            QVERIFY(window.findChild<QLabel*>("sourceInfo")->text().contains(name));
        }
    }
};
QTEST_MAIN(GuiAcceptance)
#include "gui_acceptance.moc"
