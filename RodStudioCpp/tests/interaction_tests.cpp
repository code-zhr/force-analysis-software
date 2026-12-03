#include "window.h"
#include "sheardialog.h"
#include "momentchart.h"
#include "symbolicchart.h"
#include "displayformat.h"
#include "freebodydialog.h"
#include "jointdialog.h"
#include "selectioneditor.h"
#include <QClipboard>
#include <QSettings>
#include <QMenuBar>
#include <QMimeData>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QDrag>
#include "templatebutton.h"
#include <QSpinBox>
#include <QCheckBox>
#include <QTreeWidget>
#include <QApplication>
#include <QAction>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include "numberedit.h"
#include <QClipboard>
#include <QSettings>
#include <QMenuBar>
#include <QMimeData>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QDrag>
#include "templatebutton.h"
#include <QLocale>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QJsonDocument>
#include <QJsonArray>
#include <QInputDialog>
#include <QLabel>
#include <QTableWidget>
#include <QScrollArea>
#include <QTabWidget>
#include <QLineEdit>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPushButton>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <cmath>
#include <functional>
#include <iostream>

namespace {
void require(bool value,const char* why="assertion failed"){if(!value)throw std::runtime_error(why);}
void close(double a,double b){require(std::abs(a-b)<1e-6,"numeric result differs");}
struct FormatGuard{int decimals=DisplayFormat::decimals();bool fractions=DisplayFormat::preferFractions();~FormatGuard(){DisplayFormat::setOptions(decimals,fractions);}};
struct AppViewGuard{CanvasDisplayOptions options=CanvasDisplayOptions::load();int decimals=DisplayFormat::decimals();bool fractions=DisplayFormat::preferFractions();QVariant migrated=QSettings().value("display/decimalDefaultV0160",true);~AppViewGuard(){options.save();DisplayFormat::setOptions(decimals,fractions);DisplayFormat::save();QSettings().setValue("display/decimalDefaultV0160",migrated);}};
void settle(){QApplication::processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);}
template<class T>T* child(QWidget* parent,const char* name){
    for(auto*object:parent->findChildren<QObject*>(QString::fromUtf8(name)))
        if(auto*widget=dynamic_cast<T*>(object))return widget;
    throw std::runtime_error("widget not found");
}
QPushButton* button(QWidget* parent,const QString& text){for(auto*b:parent->findChildren<QPushButton*>())if(b->text()==text)return b;throw std::runtime_error("button not found");}
void numericVisible(NumberEdit* field){
    settle();
    auto*editor=field;
    require(editor->isVisible(),"numeric editor hidden");
    require(editor->findChildren<QLineEdit*>().isEmpty(),"numeric editor must not be nested");
    require(!editor->text().isEmpty(),"numeric text missing");
    require(editor->height()>=editor->fontMetrics().height()+4,"numeric text clipped vertically");
    // Check actual painted glyphs. Reading value() alone cannot catch blank fields.
    editor->deselect();
    // Remove the caret from the capture: a caret is not evidence that the value was painted.
    // This does not change the field's text or its committed model value.
    editor->clearFocus();
    QApplication::processEvents();
    // Capture the complete parent window, then inspect the displayed field.
    // Rendering a child in isolation can miss clipping by an enclosing widget.
    const auto position=editor->mapTo(editor->window(),QPoint(0,0));
    auto windowImage=editor->window()->grab().toImage();
    const auto ratio=windowImage.devicePixelRatio();
    const QRect area(qRound((position.x()+2)*ratio),qRound((position.y()+3)*ratio),
                     qRound((editor->width()-4)*ratio),qRound((editor->height()-6)*ratio));
    auto image=windowImage.copy(area).convertToFormat(QImage::Format_RGB32);
    int ink=0,columns=0;
    for(int x=0;x<image.width();++x){
        bool painted=false;
        for(int y=2;y<image.height()-2;++y){
            auto c=image.pixelColor(x,y);
            if(c.red()<150&&c.green()<150&&c.blue()<150){++ink;painted=true;}
        }
        if(painted)++columns;
    }
    // A single "1" is a narrow glyph and may occupy only about one device-pixel
    // column. Requiring three columns falsely reports it as blank. Requiring a
    // minimum ink area plus at least one CSS-pixel column still rejects an empty field.
    const double scale=image.devicePixelRatio();
    const bool painted=ink>=8*scale*scale&&columns>=scale;
    if(!painted){
        std::cerr<<"Numeric paint: field="<<field->objectName().toStdString()<<" text="<<editor->text().toStdString()<<" ink="<<ink<<" columns="<<columns<<" size="<<image.width()<<"x"<<image.height()<<std::endl;
        auto dir=qEnvironmentVariable("RODSTUDIO_TEST_PREVIEW_DIR");
        if(!dir.isEmpty())image.save(dir+"/failed-"+field->objectName()+".png");
    }
    require(painted,"numeric digits not painted");
}
void type(NumberEdit* field,const QString& value){field->setFocus();QTest::keyClick(field,Qt::Key_A,Qt::ControlModifier);QTest::keyClicks(field,value);QTest::keyClick(field,Qt::Key_Tab);numericVisible(field);}
void drag(Canvas& canvas,QPointF a,QPointF b){
    auto start=canvas.toScreen(a),end=canvas.toScreen(b);QTest::mousePress(&canvas,Qt::LeftButton,Qt::NoModifier,start.toPoint());
    QMouseEvent move(QEvent::MouseMove,end,canvas.mapToGlobal(end.toPoint()),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(&canvas,&move);
    QTest::mouseRelease(&canvas,Qt::LeftButton,Qt::NoModifier,end.toPoint());settle();
}
void screenDrag(Canvas&canvas,QPointF start,QPointF end,Qt::KeyboardModifiers modifiers=Qt::NoModifier){
    QTest::mousePress(&canvas,Qt::LeftButton,modifiers,start.toPoint());QMouseEvent move(QEvent::MouseMove,end,canvas.mapToGlobal(end.toPoint()),Qt::NoButton,Qt::LeftButton,modifiers);QApplication::sendEvent(&canvas,&move);QTest::mouseRelease(&canvas,Qt::LeftButton,modifiers,end.toPoint());settle();
}
void boxAll(Canvas&canvas){screenDrag(canvas,{4,42},{double(canvas.width()-4),double(canvas.height()-42)});}
void preset(MainWindow&w,const QString&key){auto*box=child<QComboBox>(&w,"canvasDisplayPreset");box->setCurrentIndex(box->findData(key));settle();}
int marks(const Canvas&c,const QString&kind){int count=0;for(const auto&mark:c.labelMarks())count+=mark.kind==kind;return count;}
bool deliverTemplate(Canvas&c,const QString&type,QPointF pixel){QMimeData mime;mime.setData("application/x-rod-studio-template",type.toUtf8());QDragEnterEvent enter(pixel,Qt::CopyAction,&mime,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(&c,&enter);if(!enter.isAccepted())return false;QDragMoveEvent move(pixel,Qt::CopyAction,&mime,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(&c,&move);QDropEvent drop(pixel,Qt::CopyAction,&mime,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(&c,&drop);settle();return drop.isAccepted();}
Model denseLabels(){auto m=Model::example("beam");for(int i=0;i<6;++i){Load l;l.type="point";l.memberId="M1";l.t=.44+.025*i;l.setComponent("fy",QString("-%1*F").arg(i+1));m.addLoad(l);}for(int i=0;i<3;++i){Load l;l.type="moment";l.memberId="M1";l.t=.48+.025*i;l.setComponent("mz",QString("%1*C").arg(i+1));m.addLoad(l);}Load q;q.type="uniform";q.memberId="M1";q.start=.2;q.end=.8;q.setComponent("qy",QString("-q"));m.addLoad(q);return m;}
Model saved(){auto path=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/autosave.json";QFile f(path);require(f.open(QIODevice::ReadOnly),"autosave missing");return Model::fromJson(QJsonDocument::fromJson(f.readAll()).object());}
// Run a modal dialog through its real buttons and report assertions outside Qt's event loop.
void dialogAction(const std::function<void()>& open,const std::function<void(QDialog*)>& fill){
    std::exception_ptr error;
    QTimer::singleShot(0,[&]{auto*d=qobject_cast<QDialog*>(QApplication::activeModalWidget());try{require(d,"dialog missing");fill(d);}catch(...){error=std::current_exception();if(d)d->reject();}});
    open();settle();if(error)std::rethrow_exception(error);
}
void accept(QDialog*d){child<QDialogButtonBox>(d,"")->button(QDialogButtonBox::Ok)->click();}
void coordinates(MainWindow&w,bool numeric,const QString&parameter="L",double reference=1){
    dialogAction([&]{child<QPushButton>(&w,"symbolicLengthSettings")->click();},[&](QDialog*d){child<QComboBox>(d,"coordinateModeChoice")->setCurrentIndex(numeric?0:1);if(!numeric)child<QLineEdit>(d,"geometryParameter")->setText(parameter);type(child<NumberEdit>(d,"geometryReference"),DisplayFormat::input(reference));accept(d);});
}
void undo(MainWindow&w){for(auto*a:w.findChildren<QAction*>())if(a->text()=="撤销"){a->trigger();settle();return;}throw std::runtime_error("undo missing");}
void action(MainWindow&w,const QString&text){for(auto*a:w.findChildren<QAction*>())if(a->text()==text){a->trigger();return;}throw std::runtime_error("action missing");}
void capture(QWidget*w,const char*name){auto dir=qEnvironmentVariable("RODSTUDIO_TEST_PREVIEW_DIR");if(!dir.isEmpty()){QDir().mkpath(dir);w->grab().save(dir+"/"+name);}}
void hingeBoundaryPainted(QWidget*w){
    require(w->isVisible(),"hinge chart is hidden");const auto image=w->grab().toImage();int purple=0;
    for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x){const auto c=image.pixelColor(x,y);if(c.blue()>c.red()+25&&c.red()>c.green()+10&&c.red()<180)++purple;}
    require(purple>25,"hinge boundary not painted");
}
void painted(QWidget*curve,bool positive,bool negative){
    require(curve->isVisible(),"symbolic curve is hidden");const auto image=curve->grab().toImage();int green=0,red=0;
    for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x){const auto color=image.pixelColor(x,y);if(color.green()>color.red()+40&&color.green()>color.blue()+5)++green;if(color.red()>color.green()+40&&color.red()>color.blue()+20)++red;}
    require(!positive||green>100,"positive symbolic curve not painted");require(!negative||red>100,"negative symbolic curve not painted");
}
}
int main(int argc,char**argv){
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication app(argc,argv);QTemporaryDir data;require(data.isValid());qputenv("XDG_DATA_HOME",data.path().toUtf8());qputenv("XDG_CONFIG_HOME",(data.path()+"/config").toUtf8());qputenv("XDG_CONFIG_HOME",(data.path()+"/config").toUtf8());
    app.setOrganizationName("RodStudioTests");app.setApplicationName("Interaction");
    CanvasDisplayOptions::preset("full").save();QSettings().setValue("display/decimalDefaultV0160",true);DisplayFormat::setOptions(6,true);
    QVector<QPair<QString,std::function<void()>>> tests;
    auto test=[&](QString name,std::function<void()> fn){tests.push_back({name,fn});};
    test("central load paints two segment dimensions and the whole length",[]{
        MainWindow w(true);w.show();settle();action(w,"符号杆长 · 4*a 集中力");settle();auto*canvas=child<Canvas>(&w,"modelCanvas");canvas->fit();settle();const auto marks=canvas->dimensionMarks();int halves=0,totals=0;const auto image=canvas->grab().toImage();const double scale=image.devicePixelRatio();
        for(const auto&mark:marks){if(mark.text=="2*a")++halves;if(mark.total&&mark.text=="总长 4*a")++totals;
            const QRect area(qFloor(mark.bounds.left()*scale),qFloor(mark.bounds.top()*scale),qCeil(mark.bounds.width()*scale),qCeil(mark.bounds.height()*scale));int ink=0;
            for(int y=std::max(0,area.top());y<std::min(image.height(),area.bottom());++y)for(int x=std::max(0,area.left());x<std::min(image.width(),area.right());++x){const auto color=image.pixelColor(x,y);if(color.red()<150&&color.blue()>color.red()+10&&color.green()>color.red()+10)++ink;}
            require(ink>5,"dimension text not painted");
        }require(halves==2&&totals==1,"four a dimensions missing");capture(&w,"dimensions-two-a-two-a.png");action(w,"显示分段尺寸");settle();require(canvas->dimensionMarks().isEmpty());action(w,"显示分段尺寸");settle();require(canvas->dimensionMarks().size()==marks.size());
    });
    test("selected force shows its distances to the left and right supports",[]{
        MainWindow w(true);w.show();settle();action(w,"符号杆长 · 4*a 集中力");settle();auto*tree=child<QTreeWidget>(&w,"modelTree");const auto items=tree->findItems("P1",Qt::MatchExactly|Qt::MatchRecursive);require(items.size()==1);tree->setCurrentItem(items.first());settle();const auto text=child<QLabel>(&w,"loadEndDistances")->text();require(text.contains("左侧铰支座 N1")&&text.contains("右侧活动铰支座 N2")&&text.count("2*a")==2);capture(&w,"load-local-distances.png");
    });
    test("uniform load sidebar shows distances for both interval boundaries",[]{
        MainWindow w(true);w.show();settle();action(w,"符号杆长 · 4*a 均布荷载");settle();auto*tree=child<QTreeWidget>(&w,"modelTree");const auto items=tree->findItems("Q1",Qt::MatchExactly|Qt::MatchRecursive);require(items.size()==1);tree->setCurrentItem(items.first());settle();const auto text=child<QLabel>(&w,"loadEndDistances")->text();require(text.contains("区段起点")&&text.contains("区段终点")&&text.count("4*a")==2);capture(&w,"uniform-local-distances.png");
    });
    test("display preferences preserve raw model geometry and pending coordinate edits",[]{
        FormatGuard guard;MainWindow w(true);w.show();settle();action(w,"符号杆长 · 4*a 集中力");settle();auto*tree=child<QTreeWidget>(&w,"modelTree");tree->setCurrentItem(tree->findItems("M1",Qt::MatchExactly|Qt::MatchRecursive).first());settle();
        dialogAction([&]{child<QPushButton>(&w,"editMemberLength")->click();},[](QDialog*d){type(child<NumberEdit>(d,"memberLength"),"4.1234567*a");accept(d);});const auto before=saved().toJson();type(child<NumberEdit>(&w,"memberBx"),"4.7654321*a");
        dialogAction([&]{action(w,"数字显示精度");},[](QDialog*d){child<QSpinBox>(d,"decimalPlaces")->setValue(2);child<QCheckBox>(d,"preferSimpleFractions")->setChecked(false);capture(d,"display-precision-options.png");accept(d);});
        require(saved().toJson()==before);require(child<NumberEdit>(&w,"memberBx")->text()=="4.7654321*a");require(DisplayFormat::decimals()==2&&!DisplayFormat::preferFractions());
        tree->setCurrentItem(tree->findItems("P1",Qt::MatchExactly|Qt::MatchRecursive).first());settle();require(child<QLabel>(&w,"loadEndDistances")->text().count("2.06*a")==2);capture(&w,"display-rounded-distances.png");
    });
    test("numeric analysis precision refreshes tables without changing stored results",[]{
        FormatGuard guard;auto model=SymbolicSolver::substitute(Model::example("symbol_point"),{{"F",7.1234}});ShearDialog d(model,{},nullptr,true);d.show();settle();auto*chart=child<MomentChart>(&d,"momentChart");const auto before=chart->result()->maxAbs;
        dialogAction([&]{child<QPushButton>(&d,"analysisDisplayPrecision")->click();},[](QDialog*settings){child<QSpinBox>(settings,"decimalPlaces")->setValue(2);accept(settings);});
        require(chart->result()->maxAbs==before);require(child<QLabel>(&d,"shearSummary")->text().contains("10.69"));require(child<QTableWidget>(&d,"shearReactions")->item(0,4)->text()=="3.56");capture(&d,"display-numeric-analysis.png");
    });
    test("symbolic precision changes preserve reference values component selection and table sizes",[]{
        FormatGuard guard;ShearDialog d(Model::example("symbol_mixed"),{},nullptr,true);d.show();settle();auto*page=child<SymbolicChartPage>(&d,"symbolMomentPage");page->setReferenceValues({{"F",10},{"q",2},{"a",3}});auto*selector=child<QComboBox>(&d,"symbolMomentSelector");selector->setCurrentIndex(selector->findData(0));const int rows=child<QTableWidget>(&d,"symbolicFormulas")->rowCount();
        dialogAction([&]{child<QPushButton>(&d,"analysisDisplayPrecision")->click();},[](QDialog*settings){child<QSpinBox>(settings,"decimalPlaces")->setValue(3);child<QCheckBox>(settings,"preferSimpleFractions")->setChecked(false);accept(settings);});
        require(page->referenceValues().value("F")==10&&page->referenceValues().value("q")==2&&page->referenceValues().value("a")==3);require(child<QComboBox>(&d,"symbolMomentSelector")->currentData().toInt()==0);require(child<QTableWidget>(&d,"symbolicFormulas")->rowCount()==rows);close(page->combinedCurve()->component().coefficient.valueAt(3),15);
        child<QTabWidget>(&d,"shearTabs")->setCurrentIndex(6);settle();type(child<NumberEdit>(&d,"parameter_F"),"10");type(child<NumberEdit>(&d,"parameter_q"),"2");type(child<NumberEdit>(&d,"parameter_a"),"3");button(&d,"代入并绘图")->click();settle();
        const double numeric=child<MomentChart>(&d,"momentChart")->result()->maxAbs;
        dialogAction([&]{child<QPushButton>(&d,"analysisDisplayPrecision")->click();},[](QDialog*settings){child<QSpinBox>(settings,"decimalPlaces")->setValue(2);accept(settings);});
        require(child<MomentChart>(&d,"momentChart")->isVisible()&&child<MomentChart>(&d,"momentChart")->result()->maxAbs==numeric);require(child<NumberEdit>(&d,"parameter_F")->text()=="10");require(child<QTableWidget>(&d,"symbolicFormulas")->rowCount()==rows);
    });
    test("direction buttons keep full input precision after display rounding is enabled",[]{
        FormatGuard guard;DisplayFormat::setOptions(2,false);MainWindow w(true);w.show();settle();action(w,"简支梁");settle();
        dialogAction([&]{child<QPushButton>(&w,"precise_point")->click();},[](QDialog*d){auto*fy=child<NumberEdit>(d,"loadFy");type(fy,"0.1234567891234567*F");button(d,"向下")->click();const auto value=Expression::parse(fy->text()).evaluate({{"F",1}});require(std::abs(value+.1234567891234567)<1e-16);accept(d);});require(std::abs(saved().loads.first().expression("fy").evaluate({{"F",1}})+.1234567891234567)<1e-16);
    });
    test("symbolic four a beam draws symbolic axis values sections and formulas",[]{
        ShearDialog d(Model::example("length_point"),{},nullptr,true);d.show();settle();auto*page=child<SymbolicChartPage>(&d,"symbolMomentPage");auto*curve=page->combinedCurve();
        require(curve->distanceText(0)=="0"&&curve->distanceText(1)=="a"&&curve->distanceText(2)=="2*a"&&curve->distanceText(4)=="4*a");require(curve->valueText(2)=="F*a");painted(curve,true,false);
        require(child<NumberEdit>(&d,"shearBx")->text()=="4*a");require(child<QLabel>(&d,"symbolMomentReadout")->text().contains("s=2*a"));
        auto*formulas=child<QTableWidget>(&d,"symbolicFormulas");require(formulas->item(0,1)->text()=="2*a"&&formulas->item(1,1)->text()=="4*a");capture(&d,"length-four-a-moment.png");
        auto*tabs=child<QTabWidget>(&d,"shearTabs");tabs->setCurrentIndex(0);settle();auto*shear=child<SymbolicChartPage>(&d,"symbolShearPage")->combinedCurve();require(shear->distanceText(4)=="4*a");painted(shear,true,true);capture(&d,"length-four-a-shear.png");
        tabs->setCurrentIndex(5);settle();type(child<NumberEdit>(&d,"symbolicSection"),"2*a");button(&d,"求截面表达式")->click();settle();require(child<QLabel>(&d,"symbolicSectionResult")->text().contains("F*a"));
    });
    test("symbolic geometry previews scale physical coordinates and preserve symbolic axis on return",[]{
        ShearDialog d(Model::example("length_point"),{},nullptr,true);d.show();settle();auto*tabs=child<QTabWidget>(&d,"shearTabs");tabs->setCurrentIndex(6);settle();
        type(child<NumberEdit>(&d,"parameter_F"),"10");type(child<NumberEdit>(&d,"parameter_a"),"2");button(&d,"代入并绘图")->click();settle();auto*chart=child<MomentChart>(&d,"momentChart");require(chart->result().has_value());close(chart->result()->shear.length,8);close(chart->result()->maxAbs,20);capture(&d,"length-numeric-preview.png");
        button(&d,"显示符号图")->click();settle();require(child<SymbolicChartPage>(&d,"symbolMomentPage")->combinedCurve()->distanceText(4)=="4*a");require(child<NumberEdit>(&d,"shearBx")->text()=="4*a");
        for(const auto&value:QStringList{"0","-1"}){tabs->setCurrentIndex(6);settle();type(child<NumberEdit>(&d,"parameter_a"),value);button(&d,"代入并绘图")->click();settle();require(!chart->result());require(child<QLabel>(&d,"shearMessage")->text().contains("大于 0"));}
    });
    test("member length follows the explicitly chosen symbolic mode and can be undone",[]{
        MainWindow w(true);w.show();settle();action(w,"简支梁");settle();auto*c=child<Canvas>(&w,"modelCanvas");c->fit();QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,c->toScreen({3,0}).toPoint());settle();
        dialogAction([&]{child<QPushButton>(&w,"symbolicLengthSettings")->click();},[](QDialog*d){child<QComboBox>(d,"coordinateModeChoice")->setCurrentIndex(1);accept(d);});
        dialogAction([&]{child<QPushButton>(&w,"editMemberLength")->click();},[](QDialog*d){type(child<NumberEdit>(d,"memberLength"),"4*a");capture(d,"length-property-dialog.png");accept(d);});
        auto model=saved();require(model.lengthParameter=="a");close(model.length("M1"),4);require(child<NumberEdit>(&w,"memberBx")->text()=="4*a");capture(&w,"length-property.png");undo(w);require(saved().lengthParameter=="a");close(saved().length("M1"),6);undo(w);require(saved().lengthParameter.isEmpty());
    });
    test("coordinate member entry accepts four a after choosing symbolic coordinates",[]{
        MainWindow w(true);w.show();settle();dialogAction([&]{action(w,"新建");},[](QDialog*d){auto*input=qobject_cast<QInputDialog*>(d);input->setTextValue("符号杆长检查");input->accept();});
        dialogAction([&]{child<QPushButton>(&w,"symbolicLengthSettings")->click();},[](QDialog*d){child<QComboBox>(d,"coordinateModeChoice")->setCurrentIndex(1);accept(d);});
        dialogAction([&]{child<QPushButton>(&w,"preciseMember")->click();},[](QDialog*d){const auto fields=NumberEdit::findAll(d);require(fields.size()==4);type(fields[0],"0");type(fields[1],"0");type(fields[2],"4*a");type(fields[3],"0");capture(d,"length-input.png");accept(d);});
        auto model=saved();require(model.lengthParameter=="a"&&model.members.size()==1);close(model.length("M1"),4);require(child<NumberEdit>(&w,"memberBx")->text()=="4*a");
    });
    test("load positions accept symbolic distances and uniform endpoints",[]{
        MainWindow w(true);w.show();settle();action(w,"符号杆长 · 4*a 集中力");settle();
        dialogAction([&]{child<QPushButton>(&w,"precise_point")->click();},[](QDialog*d){require(child<NumberEdit>(d,"loadDistance")->text()=="2*a");type(child<NumberEdit>(d,"loadDistance"),"a");type(child<NumberEdit>(d,"loadFy"),"-P");accept(d);});
        auto model=saved();require(model.lengthParameter=="a"&&model.loads.size()==2);close(model.loads.last().t,.25);
        dialogAction([&]{child<QPushButton>(&w,"precise_uniform")->click();},[](QDialog*d){type(child<NumberEdit>(d,"loadStart"),"a");type(child<NumberEdit>(d,"loadEnd"),"3*a");type(child<NumberEdit>(d,"loadFy"),"-q");capture(d,"length-load-positions.png");accept(d);});
        model=saved();close(model.loads.last().start,.25);close(model.loads.last().end,.75);
    });
    test("common length parameter settings apply to existing geometry and can be undone",[]{
        MainWindow w(true);w.show();settle();dialogAction([&]{child<QPushButton>(&w,"symbolicLengthSettings")->click();},[](QDialog*d){child<QComboBox>(d,"coordinateModeChoice")->setCurrentIndex(1);child<QLineEdit>(d,"geometryParameter")->setText("L");accept(d);});
        require(saved().lengthParameter=="L");undo(w);require(saved().lengthParameter.isEmpty());
    });
    test("symbolic geometry saves and reopens through the file dialogs",[]{
        MainWindow w(true);w.show();settle();action(w,"符号杆长 · 4*a 集中力");settle();QTemporaryDir output;const auto path=output.filePath("length_model.json");
        dialogAction([&]{action(w,"保存");},[&](QDialog*d){auto*file=qobject_cast<QFileDialog*>(d);require(file);file->selectFile(path);QMetaObject::invokeMethod(file,"accept",Qt::DirectConnection);});
        MainWindow reopened(true);reopened.show();settle();dialogAction([&]{action(reopened,"打开 JSON");},[&](QDialog*d){auto*file=qobject_cast<QFileDialog*>(d);require(file);file->selectFile(path);QMetaObject::invokeMethod(file,"accept",Qt::DirectConnection);});
        require(saved().lengthParameter=="a"&&saved().toJson()["version"]==5);
        dialogAction([&]{action(reopened,"弯矩图");},[](QDialog*d){require(child<NumberEdit>(d,"shearBx")->text()=="4*a");require(child<SymbolicChartPage>(d,"symbolMomentPage")->combinedCurve()->valueText(2)=="F*a");capture(d,"length-reopened.png");d->reject();});
    });
    test("unassigned F immediately paints both symbolic diagrams with their actual symbol labels",[]{
        ShearDialog d(Model::example("symbol_point"),{},nullptr,true);d.show();settle();auto*tabs=child<QTabWidget>(&d,"shearTabs");
        require(tabs->currentIndex()==1);auto*moment=child<SymbolicChartPage>(&d,"symbolMomentPage");require(moment->result().has_value()&&moment->curves().size()==1);
        auto*curve=moment->combinedCurve();require(curve->valueText(3)=="3*F/2");painted(curve,true,false);require(child<NumberEdit>(&d,"parameter_F")->text().isEmpty());capture(&d,"symbolic-moment-F.png");
        tabs->setCurrentIndex(0);settle();auto*shear=child<SymbolicChartPage>(&d,"symbolShearPage");require(shear->curves().size()==1);require(shear->combinedCurve()->valueText(3,false)=="F/2");require(shear->combinedCurve()->valueText(3,true)=="-F/2");painted(shear->combinedCurve(),true,true);capture(&d,"symbolic-shear-F.png");
    });
    test("symbolic uniform load paints an exact parabola instead of endpoint chords",[]{
        ShearDialog d(Model::example("symbol_uniform"),{},nullptr,true);d.show();settle();auto*curve=child<SymbolicChartPage>(&d,"symbolMomentPage")->combinedCurve();
        require(curve->valueText(1.5)=="27*q/8");require(curve->valueText(3)=="9*q/2");painted(curve,true,false);
        const auto area=curve->plotRect();const auto image=curve->grab().toImage();const double ratio=image.devicePixelRatio();
        const QPoint expected(qRound((area.left()+area.width()/4)*ratio),qRound((area.center().y()-(27./8)/5*area.height()/2)*ratio));
        bool parabola=false;const int radius=qCeil(3*ratio);
        for(int y=expected.y()-radius;y<=expected.y()+radius;++y)for(int x=expected.x()-radius;x<=expected.x()+radius;++x){const auto c=image.pixelColor(x,y);if(c.green()<180&&c.green()>c.red()+50&&c.green()>c.blue()+5)parabola=true;}
        require(parabola,"symbolic moment curve was drawn as a chord");capture(&d,"symbolic-moment-q.png");
    });
    test("symbolic couple draws the signed jump and hover reads symbolic section values",[]{
        ShearDialog d(Model::example("symbol_couple"),{},nullptr,true);d.show();settle();auto*page=child<SymbolicChartPage>(&d,"symbolMomentPage");auto*curve=page->combinedCurve();
        require(curve->valueText(3,false)=="a^2*q/2");require(curve->valueText(3,true)=="-a^2*q/2");require(curve->valueText(6)=="0","roundoff was displayed as a nonzero support moment");painted(curve,true,true);capture(&d,"symbolic-moment-couple.png");
        const auto area=curve->plotRect();const QPointF position(area.left()+area.width()/4,area.center().y());
        // Offscreen cursor movement is bounded by its small virtual screen at
        // 200% DPI. Deliver the same logical Qt mouse event directly.
        QMouseEvent move(QEvent::MouseMove,position,curve->mapToGlobal(position.toPoint()),Qt::NoButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(curve,&move);settle();
        require(child<QLabel>(&d,"symbolMomentReadout")->text().contains("a^2*q"),"hover readout lost its symbols");require(!child<QLabel>(&d,"symbolMomentReadout")->text().contains("s=3 m"),"hover did not update the section distance");
    });
    test("mixed unknowns default to one combined chart and can switch to their components",[]{
        ShearDialog d(Model::example("symbol_mixed"),{},nullptr,true);d.show();settle();auto*page=child<SymbolicChartPage>(&d,"symbolMomentPage");require(page->curves().size()==3);
        auto*selector=child<QComboBox>(&d,"symbolMomentSelector");require(selector->isVisible()&&selector->count()==5&&selector->currentData().toInt()==-2);
        require(child<QLabel>(&d,"symbolMomentCaption")->text().contains("全部荷载已叠加"));require(page->combinedCurve()->isVisible());
        auto*totalViewport=child<QScrollArea>(&d,"symbolMomentScroll")->viewport();
        require(page->combinedCurve()->mapTo(totalViewport,QPoint(0,page->combinedCurve()->height())).y()<=totalViewport->height()+2,"combined diagram clips its lower axis");
        for(auto*c:page->curves())require(!c->isVisible());
        const auto combined=child<QLabel>(&d,"symbolMomentReadout")->text();require(combined.contains("F")&&combined.contains("q")&&combined.contains("a^2"));
        const auto formula=child<QLabel>(&d,"symbolMomentFormula")->text();require(formula.contains("F")&&formula.contains("q")&&formula.contains("a^2"));painted(page->combinedCurve(),true,false);capture(&d,"symbolic-mixed-combined.png");
        selector->setCurrentIndex(3);settle();settle();require(!page->combinedCurve()->isVisible());require(!page->curves()[0]->parentWidget()->isVisible()&&page->curves()[1]->parentWidget()->isVisible());require(child<QLabel>(&d,"symbolMomentReadout")->text()==combined);
        auto*viewport=child<QScrollArea>(&d,"symbolMomentScroll")->viewport();auto*curve=page->curves()[1];const auto bottom=curve->mapTo(viewport,QPoint(0,curve->height())).y();require(bottom<=viewport->height()+2,"selected symbolic plot clips its lower axis");capture(&d,"symbolic-mixed-selected.png");
        selector->setCurrentIndex(1);settle();for(auto*c:page->curves())require(c->isVisible());capture(&d,"symbolic-mixed-all.png");
        selector->setCurrentIndex(0);settle();require(page->combinedCurve()->isVisible());
    });
    test("combined reference controls update both charts while preserving symbolic total labels",[]{
        ShearDialog d(Model::example("symbol_mixed"),{},nullptr,true);d.show();settle();
        auto*moment=child<SymbolicChartPage>(&d,"symbolMomentPage");auto*shear=child<SymbolicChartPage>(&d,"symbolShearPage");
        require(moment->referenceValues().value("F")==1);const auto expression=moment->combinedCurve()->valueText(3);
        child<QPushButton>(&d,"symbolMomentAdjustReferences")->click();settle();
        type(child<NumberEdit>(&d,"momentReference_F"),"10");type(child<NumberEdit>(&d,"momentReference_q"),"2");type(child<NumberEdit>(&d,"momentReference_a"),"3");
        child<QPushButton>(&d,"symbolMomentApplyReferences")->click();settle();
        require(moment->referenceValues()==shear->referenceValues());close(moment->referenceValues()["F"],10);close(moment->referenceValues()["q"],2);close(moment->referenceValues()["a"],3);
        close(moment->combinedCurve()->component().coefficient.valueAt(3),15);close(shear->combinedCurve()->component().coefficient.shear.valueAt(2,false),10);close(shear->combinedCurve()->component().coefficient.shear.valueAt(3,true),-2);
        require(moment->combinedCurve()->valueText(3)==expression);require(child<QLabel>(&d,"symbolMomentCaption")->text().contains("F=10"));
        for(const auto&name:QStringList{"F","q","a"})require(child<NumberEdit>(&d,("parameter_"+name).toUtf8().constData())->text().isEmpty());
        child<QPushButton>(&d,"symbolMomentAdjustReferences")->click();settle();capture(&d,"symbolic-mixed-reference-values.png");
        child<QTabWidget>(&d,"shearTabs")->setCurrentIndex(0);settle();painted(shear->combinedCurve(),true,true);capture(&d,"symbolic-mixed-combined-shear.png");
    });
    test("invalid reference values retain the previous combined curve and report the domain error",[]{
        auto m=Model::example("symbol_mixed");m.loads[0].setComponent("fy",QString("-F/a"));ShearDialog d(m,{},nullptr,true);d.show();settle();
        auto*page=child<SymbolicChartPage>(&d,"symbolMomentPage");const auto before=page->combinedCurve()->component().coefficient.valueAt(3);
        child<QPushButton>(&d,"symbolMomentAdjustReferences")->click();settle();type(child<NumberEdit>(&d,"momentReference_a"),"0");child<QPushButton>(&d,"symbolMomentApplyReferences")->click();settle();
        close(page->referenceValues()["a"],1);close(page->combinedCurve()->component().coefficient.valueAt(3),before);
        require(child<QLabel>(&d,"symbolMomentReferenceMessage")->text().contains("不能"));
    });
    test("negative and zero references change the combined drawing while preserving total symbols",[]{
        ShearDialog d(Model::example("symbol_mixed"),{},nullptr,true);d.show();settle();auto*page=child<SymbolicChartPage>(&d,"symbolMomentPage");
        const auto expression=page->combinedCurve()->valueText(3);page->setReferenceValues({{"F",-10},{"q",-2},{"a",3}});settle();
        close(page->combinedCurve()->component().coefficient.valueAt(3),-15);painted(page->combinedCurve(),false,true);require(page->combinedCurve()->valueText(3)==expression);
        page->setReferenceValues({{"F",0},{"q",0},{"a",0}});settle();close(page->combinedCurve()->component().coefficient.maxAbs,0);
        require(page->combinedCurve()->valueText(3)==expression&&expression!="0");require(child<QLabel>(&d,"symbolMomentCaption")->text().contains("F=0"));capture(&d,"symbolic-mixed-zero-reference.png");
    });
    test("numeric mixed loads display the whole rod response including both kinds of jump",[]{
        auto model=SymbolicSolver::substitute(Model::example("symbol_mixed"),{{"F",10},{"q",2},{"a",3}});
        ShearDialog d(model,{},nullptr,true);d.show();settle();const auto&r=*child<MomentChart>(&d,"momentChart")->result();
        close(r.valueAt(2,false),24);close(r.valueAt(2,true),6);close(r.valueAt(3),15);close(r.shear.valueAt(3,false),8);close(r.shear.valueAt(3,true),-2);capture(&d,"numeric-mixed-combined.png");
    });
    test("numeric preview can return to the unassigned symbolic diagram without rebuilding the model",[]{
        ShearDialog d(Model::example("symbol_point"),{},nullptr,true);d.show();settle();auto*tabs=child<QTabWidget>(&d,"shearTabs");tabs->setCurrentIndex(6);settle();type(child<NumberEdit>(&d,"parameter_F"),"10");button(&d,"代入并绘图")->click();settle();
        require(child<MomentChart>(&d,"momentChart")->isVisible());close(child<MomentChart>(&d,"momentChart")->result()->maxAbs,15);
        button(&d,"显示符号图")->click();settle();auto*page=child<SymbolicChartPage>(&d,"symbolMomentPage");require(page->isVisible());require(page->combinedCurve()->valueText(3)=="3*F/2");require(child<NumberEdit>(&d,"parameter_F")->text()=="10");painted(page->combinedCurve(),true,false);
    });
    test("invalid coordinate queries clear previously rendered symbolic diagrams",[]{
        ShearDialog d(Model::example("symbol_point"),{},nullptr,true);d.show();settle();auto*page=child<SymbolicChartPage>(&d,"symbolMomentPage");require(!page->curves().isEmpty());
        type(child<NumberEdit>(&d,"shearBy"),"1");require(!page->result()&&page->curves().isEmpty());button(&d,"计算并绘图")->click();settle();require(!page->result());require(child<QLabel>(&d,"shearMessage")->text().contains("连续"));require(!child<QPushButton>(&d,"symbolicShowCharts")->isEnabled());
    });
    test("symbolic axial loading gives drawable zero shear and moment",[]{
        auto m=Model::example("beam");Load l;l.type="point";l.memberId="M1";l.fy=0;l.setComponent("fx",QString("F"));m.addLoad(l);
        ShearDialog d(m,{},nullptr,true);d.show();settle();auto*page=child<SymbolicChartPage>(&d,"symbolMomentPage");require(page->isVisible()&&page->curves().size()==1);require(page->combinedCurve()->valueText(3)=="0");require(child<QLabel>(&d,"symbolMomentReadout")->text().contains("=0"));capture(&d,"symbolic-zero.png");
    });
    test("symbol glyphs are painted in the ordinate labels",[]{
        auto fResult=SymbolicSolver::calculate(Model::example("symbol_point"),{0,0},{6,0});auto m=Model::example("symbol_point");m.loads[0].setComponent("fy",QString("-P"));auto pResult=SymbolicSolver::calculate(m,{0,0},{6,0});
        SymbolicCurve fCurve(fResult.components.first(),true,0),pCurve(pResult.components.first(),true,0);fCurve.resize(700,300);pCurve.resize(700,300);fCurve.show();pCurve.show();settle();
        const auto fImage=fCurve.grab().toImage(),pImage=pCurve.grab().toImage();int different=0;const double ratio=fImage.devicePixelRatio();const int edge=qRound((std::min(fCurve.plotRect().left(),pCurve.plotRect().left())-10)*ratio);
        for(int y=0;y<fImage.height();++y)for(int x=0;x<edge;++x)if(fImage.pixel(x,y)!=pImage.pixel(x,y))++different;
        require(different>10,"changing F to P did not change any painted axis glyphs");
    });
    test("proportional composite expressions share one symbolic curve",[]{
        auto m=Model::example("symbol_point");m.loads[0].setComponent("fy",QString("-(F+P)/2"));ShearDialog d(m,{},nullptr,true);d.show();settle();auto*page=child<SymbolicChartPage>(&d,"symbolMomentPage");require(page->curves().size()==1);require(page->combinedCurve()->valueText(3)=="3*F/4 + 3*P/4");painted(page->combinedCurve(),true,false);capture(&d,"symbolic-composite-force.png");
    });
    test("long symbolic ordinates retain full expressions in the section readout",[]{
        auto m=Model::example("symbol_couple");m.loads[0].setComponent("mz",QString("q_long_parameter_name*a_long_parameter_name^2"));ShearDialog d(m,{},nullptr,true);d.show();settle();auto*page=child<SymbolicChartPage>(&d,"symbolMomentPage");require(page->isVisible());
        const auto text=child<QLabel>(&d,"symbolMomentReadout")->text();require(text.contains("a_long_parameter_name^2")&&text.contains("q_long_parameter_name"));painted(page->combinedCurve(),true,true);capture(&d,"symbolic-long-expression.png");
    });
    test("symbolic force gives formula and reaction tables before any numeric assignment",[]{
        ShearDialog d(Model::example("symbol_point"),{},nullptr,true);d.show();settle();auto*tabs=child<QTabWidget>(&d,"shearTabs");
        require(tabs->currentIndex()==1);require(tabs->isTabEnabled(0)&&tabs->isTabEnabled(1));
        require(child<SymbolicChartPage>(&d,"symbolMomentPage")->isVisible());
        require(!child<MomentChart>(&d,"momentChart")->result());require(!child<ShearChart>(&d,"shearChart")->result());
        require(child<QTableWidget>(&d,"shearReactions")->item(0,4)->text()=="F/2");
        auto*formulas=child<QTableWidget>(&d,"symbolicFormulas");require(formulas->rowCount()==2);require(formulas->item(0,4)->text().contains("F*s/2"));
        require(child<NumberEdit>(&d,"parameter_F")->text().isEmpty());
        tabs->setCurrentIndex(5);settle();type(child<NumberEdit>(&d,"symbolicSection"),"3");button(&d,"求截面表达式")->click();settle();require(child<QLabel>(&d,"symbolicSectionResult")->text().contains("3*F/2"));capture(&d,"symbol-force-formulas.png");
    });
    test("symbolic parameter preview requires explicit values and preserves formulas",[]{
        ShearDialog d(Model::example("symbol_point"),{},nullptr,true);d.show();settle();auto*tabs=child<QTabWidget>(&d,"shearTabs");tabs->setCurrentIndex(6);settle();
        const auto formula=child<QTableWidget>(&d,"symbolicFormulas")->item(0,4)->text();
        button(&d,"代入并绘图")->click();settle();require(!child<MomentChart>(&d,"momentChart")->result());require(child<QLabel>(&d,"shearMessage")->text().contains("参数 F"));
        type(child<NumberEdit>(&d,"parameter_F"),"10");button(&d,"代入并绘图")->click();settle();
        auto*chart=child<MomentChart>(&d,"momentChart");require(chart->result().has_value());close(chart->result()->maxAbs,15);
        require(child<QLabel>(&d,"shearSummary")->text().contains("代入预览"));require(child<QTableWidget>(&d,"symbolicFormulas")->item(0,4)->text()==formula);capture(&d,"symbol-force-preview.png");
        tabs->setCurrentIndex(6);settle();type(child<NumberEdit>(&d,"parameter_F"),"20");require(!chart->result());
        button(&d,"代入并绘图")->click();settle();close(chart->result()->maxAbs,30);
        tabs->setCurrentIndex(6);settle();type(child<NumberEdit>(&d,"parameter_F"),"-10");button(&d,"代入并绘图")->click();settle();close(chart->result()->valueAt(3),-15);
    });
    test("symbolic couple keeps q a squared and displays both cut limits",[]{
        ShearDialog d(Model::example("symbol_couple"),{},nullptr,true);d.show();settle();auto*tabs=child<QTabWidget>(&d,"shearTabs");tabs->setCurrentIndex(3);settle();
        auto*table=child<QTableWidget>(&d,"momentStations");bool jump=false;
        for(int i=0;i<table->rowCount();++i)if(table->item(i,0)->text()=="3"){require(table->item(i,3)->text()=="a^2*q/2");require(table->item(i,4)->text()=="-a^2*q/2");jump=true;}
        require(jump);capture(&d,"symbol-couple-values.png");tabs->setCurrentIndex(6);settle();
        type(child<NumberEdit>(&d,"parameter_a"),"2");type(child<NumberEdit>(&d,"parameter_q"),"3");capture(&d,"symbol-parameters.png");button(&d,"代入并绘图")->click();settle();
        const auto*chart=child<MomentChart>(&d,"momentChart");require(chart->result().has_value());close(chart->result()->valueAt(3,false),6);close(chart->result()->valueAt(3,true),-6);capture(&d,"symbol-couple-preview.png");
    });
    test("editing query coordinates removes stale symbolic results and preserves parameter entries",[]{
        ShearDialog d(Model::example("symbol_point"),{},nullptr,true);d.show();settle();auto*tabs=child<QTabWidget>(&d,"shearTabs");tabs->setCurrentIndex(6);settle();type(child<NumberEdit>(&d,"parameter_F"),"10");
        type(child<NumberEdit>(&d,"shearAx"),"1");require(child<QTableWidget>(&d,"symbolicFormulas")->rowCount()==0);require(child<QTableWidget>(&d,"momentStations")->rowCount()==0);
        type(child<NumberEdit>(&d,"shearBx"),"5");button(&d,"计算并绘图")->click();settle();require(child<NumberEdit>(&d,"parameter_F")->text()=="10");
        require(child<QTableWidget>(&d,"momentStations")->item(0,4)->text()=="F/2");tabs->setCurrentIndex(6);button(&d,"代入并绘图")->click();settle();close(child<MomentChart>(&d,"momentChart")->result()->valueAt(0),5);
    });
    test("main window accepts and paints a force parameter while coordinates remain numeric",[]{
        MainWindow w(true);w.show();settle();action(w,"简支梁");settle();
        dialogAction([&]{child<QPushButton>(&w,"precise_point")->click();},[](QDialog*d){
            auto*fy=child<NumberEdit>(d,"loadFy");require(fy->acceptsExpressions());require(!child<NumberEdit>(d,"loadDistance")->acceptsExpressions());type(fy,"-F");capture(d,"symbol-force-input.png");accept(d);
        });
        auto model=saved();require(model.hasSymbols());require(model.loads[0].componentText("fy")=="-F");capture(&w,"symbol-force-model.png");
        dialogAction([&]{action(w,"弯矩图");},[](QDialog*d){require(child<QTableWidget>(d,"symbolicFormulas")->rowCount()>0);require(child<QTableWidget>(d,"shearReactions")->item(0,4)->text()=="F/2");capture(d,"symbol-from-main.png");d->reject();});
    });
    test("symbolic moment entry edits saves and reopens without losing its expression",[]{
        MainWindow w(true);w.show();settle();action(w,"简支梁");settle();
        dialogAction([&]{child<QPushButton>(&w,"precise_moment")->click();},[](QDialog*d){type(child<NumberEdit>(d,"loadMz"),"q*a^2");capture(d,"symbol-moment-input.png");accept(d);});
        require(saved().loads[0].componentText("mz")=="q*a^2");
        dialogAction([&]{button(&w,"编辑集中力偶")->click();},[](QDialog*d){auto*field=child<NumberEdit>(d,"loadMz");require(field->text()=="q*a^2");numericVisible(field);accept(d);});
        QTemporaryDir output;auto path=output.filePath("symbols.json");
        dialogAction([&]{action(w,"保存");},[&](QDialog*d){auto*file=qobject_cast<QFileDialog*>(d);require(file);file->selectFile(path);QMetaObject::invokeMethod(file,"accept",Qt::DirectConnection);});
        MainWindow reopened(true);reopened.show();settle();
        dialogAction([&]{action(reopened,"打开 JSON");},[&](QDialog*d){auto*file=qobject_cast<QFileDialog*>(d);require(file);file->selectFile(path);QMetaObject::invokeMethod(file,"accept",Qt::DirectConnection);});
        require(saved().loads[0].componentText("mz")=="q*a^2");
        dialogAction([&]{action(reopened,"弯矩图");},[](QDialog*d){require(child<NumberEdit>(d,"parameter_a"));require(child<NumberEdit>(d,"parameter_q"));d->reject();});
    });
    test("direction buttons preserve an entered force symbol",[]{
        MainWindow w(true);w.show();settle();action(w,"简支梁");settle();
        dialogAction([&]{child<QPushButton>(&w,"precise_point")->click();},[](QDialog*d){type(child<NumberEdit>(d,"loadFy"),"F");button(d,"向下")->click();require(child<NumberEdit>(d,"loadFy")->text()=="-F");accept(d);});require(saved().loads[0].componentText("fy")=="-F");
    });
    test("malformed symbolic input is rejected before updating the model",[]{
        MainWindow w(true);w.show();settle();action(w,"简支梁");settle();bool warned=false;
        dialogAction([&]{child<QPushButton>(&w,"precise_point")->click();},[&](QDialog*d){type(child<NumberEdit>(d,"loadFy"),"F+");
            QTimer::singleShot(0,[&,d]{auto*warning=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());warned=warning&&warning->windowTitle().contains("表达式");if(warning)warning->accept();QTimer::singleShot(0,d,&QDialog::reject);});accept(d);
        });require(warned);require(saved().loads.isEmpty());
    });
    test("moment dialog paints the uniform-load parabola and its numerical maximum",[]{
        ShearDialog d(Model::example("moment_uniform"),{},nullptr,true);d.show();settle();
        auto*tabs=child<QTabWidget>(&d,"shearTabs");require(tabs->currentIndex()==1);
        auto*chart=child<MomentChart>(&d,"momentChart");require(chart->result().has_value());close(chart->result()->valueAt(1.5),6.75);close(chart->result()->maxAbs,9);
        const auto summary=child<QLabel>(&d,"shearSummary")->text();require(summary.contains("|M|=9")&&summary.contains("s=3"));
        auto*table=child<QTableWidget>(&d,"momentStations");bool maximum=false;
        for(int row=0;row<table->rowCount();++row)if(table->item(row,0)->text()=="3"&&table->item(row,3)->text()=="9"&&table->item(row,4)->text()=="9"&&table->item(row,5)->text().contains("极值"))maximum=true;
        require(maximum,"moment maximum missing from numeric table");
        // A straight chord from (0,0) to (3,9) gives 4.5 here; the parabola must paint 6.75.
        const auto image=chart->grab().toImage();const double ratio=image.devicePixelRatio();
        const double plotWidth=chart->width()-145,plotHeight=chart->height()-125;
        const QPoint expected(qRound((100+plotWidth*.25)*ratio),qRound((55+plotHeight/2-6.75/10*plotHeight/2)*ratio));
        bool curve=false;const int radius=qCeil(3*ratio);
        for(int y=expected.y()-radius;y<=expected.y()+radius;++y)for(int x=expected.x()-radius;x<=expected.x()+radius;++x){const auto color=image.pixelColor(x,y);if(color.green()<180&&color.green()>color.red()+50&&color.green()>color.blue()+5)curve=true;}
        require(curve,"parabolic curve missing from the painted chart");
        for(const auto*name:{"shearAx","shearAy","shearBx","shearBy"})numericVisible(child<NumberEdit>(&d,name));
        capture(&d,"moment-uniform.png");
        tabs->setCurrentIndex(3);settle();capture(&d,"moment-uniform-values.png");
        tabs->setCurrentIndex(0);settle();require(child<ShearChart>(&d,"shearChart")->result().has_value());close(chart->result()->maxAbs,9);
    });
    test("moment couple jump displays both signed limits and both curve colors",[]{
        ShearDialog d(Model::example("moment_couple"),{},nullptr,true);d.show();settle();
        auto*chart=child<MomentChart>(&d,"momentChart");require(chart->result().has_value());close(chart->result()->valueAt(3,false),6);close(chart->result()->valueAt(3,true),-6);
        auto*table=child<QTableWidget>(&d,"momentStations");bool jump=false;
        for(int row=0;row<table->rowCount();++row)if(table->item(row,0)->text()=="3"&&table->item(row,3)->text()=="6"&&table->item(row,4)->text()=="-6")jump=true;
        require(jump,"couple limits missing from moment table");const auto image=chart->grab().toImage();int positive=0,negative=0;
        for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x){const auto c=image.pixelColor(x,y);if(c.green()>c.red()+40&&c.green()>c.blue()+5)++positive;if(c.red()>c.green()+40&&c.red()>c.blue()+20)++negative;}
        require(positive>150&&negative>150,"positive or negative moment curve not painted");capture(&d,"moment-couple.png");
        child<QTabWidget>(&d,"shearTabs")->setCurrentIndex(3);settle();capture(&d,"moment-couple-values.png");
    });
    test("tiny nonzero moments remain visible as nonzero numeric results",[]{
        Model m;m.addMember({-10000,0},{10000,0});m.setSupport("N1","pin");m.setSupport("N2","roller");
        Load l;l.type="moment";l.memberId="M1";l.t=.5;l.mz=1e-7;m.addLoad(l);
        ShearDialog d(m,{},nullptr,true);d.show();settle();auto*chart=child<MomentChart>(&d,"momentChart");require(chart->result().has_value());
        auto*table=child<QTableWidget>(&d,"momentStations");bool nonzero=false;
        for(int row=0;row<table->rowCount();++row){bool ok=false;const double value=table->item(row,3)->text().toDouble(&ok);if(ok&&value>0&&std::abs(value-5e-8)<1e-20)nonzero=true;}
        require(nonzero,"small moment was displayed as zero");require(child<QLabel>(&d,"shearSummary")->text().contains("5e-08"));capture(&d,"moment-small.png");
    });
    test("typing subsegment and reversed moment coordinates clears both stale diagrams",[]{
        ShearDialog d(Model::example("moment_point"),{},nullptr,true);d.show();settle();
        auto*chart=child<MomentChart>(&d,"momentChart");type(child<NumberEdit>(&d,"shearAx"),"1");
        require(!chart->result()&&!child<ShearChart>(&d,"shearChart")->result());require(child<QTableWidget>(&d,"momentStations")->rowCount()==0);
        type(child<NumberEdit>(&d,"shearBx"),"5");button(&d,"计算并绘图")->click();settle();require(chart->result().has_value());
        close(chart->result()->valueAt(0),5);close(chart->result()->valueAt(2),15);close(chart->result()->valueAt(4),5);
        type(child<NumberEdit>(&d,"shearAx"),"5");type(child<NumberEdit>(&d,"shearBx"),"1");button(&d,"计算并绘图")->click();settle();require(chart->result().has_value());
        close(chart->result()->valueAt(0),-5);close(chart->result()->valueAt(2),-15);close(chart->result()->valueAt(4),-5);capture(&d,"moment-reversed-subsegment.png");
    });
    test("vertical moment query displays root moment and supports reversal",[]{
        ShearDialog d(Model::example("moment_vertical"),{},nullptr,true);d.show();settle();
        auto*chart=child<MomentChart>(&d,"momentChart");require(chart->result().has_value());close(chart->result()->valueAt(0),-40);close(chart->result()->valueAt(4),0);capture(&d,"moment-vertical.png");
        type(child<NumberEdit>(&d,"shearAy"),"4");type(child<NumberEdit>(&d,"shearBy"),"0");button(&d,"计算并绘图")->click();settle();require(chart->result().has_value());close(chart->result()->valueAt(0),0);close(chart->result()->valueAt(4),40);
    });
    test("toolbar moment action uses the current model and opens the moment tab",[]{
        MainWindow w(true);w.show();settle();action(w,"弯矩示例 · 简支梁均布");settle();
        dialogAction([&]{action(w,"弯矩图");},[](QDialog*dialog){
            auto*d=dynamic_cast<ShearDialog*>(dialog);require(d);require(child<QTabWidget>(d,"shearTabs")->currentIndex()==1);
            close(child<NumberEdit>(d,"shearAx")->value(),0);close(child<NumberEdit>(d,"shearBx")->value(),6);
            const auto*chart=child<MomentChart>(d,"momentChart");require(chart->result().has_value());close(chart->result()->maxAbs,9);
            for(const auto*name:{"shearAx","shearAy","shearBx","shearBy"})numericVisible(child<NumberEdit>(d,name));
            capture(d,"moment-from-main.png");d->reject();
        });
    });
    test("selected member moment button opens its connected straight chain",[]{
        MainWindow w(true);w.show();settle();auto*c=child<Canvas>(&w,"modelCanvas");c->fit();
        QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,c->toScreen({1.5,4}).toPoint());settle();
        dialogAction([&]{button(&w,"查看弯矩图")->click();},[](QDialog*dialog){
            auto*d=dynamic_cast<ShearDialog*>(dialog);require(d);require(child<QTabWidget>(d,"shearTabs")->currentIndex()==1);
            close(child<NumberEdit>(d,"shearAx")->value(),0);close(child<NumberEdit>(d,"shearAy")->value(),4);close(child<NumberEdit>(d,"shearBx")->value(),6);close(child<NumberEdit>(d,"shearBy")->value(),4);
            require(child<MomentChart>(d,"momentChart")->result().has_value());d->reject();
        });
    });
    test("invalid moment query clears old graph and numeric values with an explicit error",[]{
        ShearDialog d(Model::example("moment_uniform"),{},nullptr,true);d.show();settle();
        require(child<MomentChart>(&d,"momentChart")->result().has_value());type(child<NumberEdit>(&d,"shearBy"),"1");button(&d,"计算并绘图")->click();settle();
        require(!child<MomentChart>(&d,"momentChart")->result());require(!child<ShearChart>(&d,"shearChart")->result());
        require(child<QTableWidget>(&d,"momentStations")->rowCount()==0);require(child<QLabel>(&d,"shearMessage")->text().contains("连续"));capture(&d,"moment-invalid.png");
    });
    test("shear dialog paints a point load diagram and both one sided values",[]{
        auto m=Model::example("beam");Load l;l.type="point";l.memberId="M1";l.t=.5;l.fy=-10;m.addLoad(l);
        ShearDialog d(m);d.show();settle();auto*chart=child<ShearChart>(&d,"shearChart");require(chart->result().has_value());
        close(chart->result()->valueAt(3,false),5);close(chart->result()->valueAt(3,true),-5);
        auto*stations=child<QTableWidget>(&d,"shearStations");require(stations->rowCount()==3);require(stations->item(1,3)->text()=="5"&&stations->item(1,4)->text()=="-5");
        require(child<QTableWidget>(&d,"shearReactions")->rowCount()==2);
        const auto image=chart->grab().toImage();int positive=0,negative=0;
        for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x){const auto c=image.pixelColor(x,y);if(c.green()>c.red()+40&&c.green()>c.blue()+5)++positive;if(c.red()>c.green()+40&&c.red()>c.blue()+20)++negative;}
        require(positive>150&&negative>150,"shear curve missing from rendered chart");capture(&d,"shear-point.png");
    });
    test("small nonzero shear is preserved in displayed numeric results",[]{
        Model m;m.addMember({-10000,0},{10000,0});m.setSupport("N1","pin");m.setSupport("N2","roller");
        Load l;l.type="moment";l.memberId="M1";l.mz=1e-7;m.addLoad(l);
        ShearDialog d(m);d.show();settle();const auto*chart=child<ShearChart>(&d,"shearChart");require(chart->result().has_value());
        const double value=child<QTableWidget>(&d,"shearStations")->item(0,4)->text().toDouble();
        require(value>0&&std::abs(value-5e-12)<1e-20,"nonzero shear displayed as zero");
    });
    test("typing query endpoints clears stale results then calculates subsegment",[]{
        auto m=Model::example("beam");Load l;l.type="point";l.memberId="M1";l.t=.5;l.fy=-10;m.addLoad(l);
        ShearDialog d(m);d.show();settle();auto*chart=child<ShearChart>(&d,"shearChart");
        type(child<NumberEdit>(&d,"shearAx"),"1");require(!chart->result());require(child<QTableWidget>(&d,"shearStations")->rowCount()==0);
        type(child<NumberEdit>(&d,"shearBx"),"5");button(&d,"计算并绘图")->click();settle();require(chart->result().has_value());close(chart->result()->length,4);
        close(chart->result()->valueAt(2,false),5);close(chart->result()->valueAt(2,true),-5);capture(&d,"shear-subsegment.png");
    });
    test("shear coordinates support vertical and reversed query",[]{
        auto m=Model::example("cantilever_v");ShearDialog d(m);d.show();settle();
        auto*chart=child<ShearChart>(&d,"shearChart");require(chart->result().has_value());close(chart->result()->valueAt(2),10);
        type(child<NumberEdit>(&d,"shearAy"),"4");type(child<NumberEdit>(&d,"shearBy"),"0");
        button(&d,"计算并绘图")->click();settle();require(chart->result().has_value());close(chart->result()->valueAt(2),10);capture(&d,"shear-vertical.png");
    });
    test("invalid query and unsupported structure show reasons without stale graph",[]{
        auto m=Model::example("cantilever_h");ShearDialog d(m);d.show();settle();
        type(child<NumberEdit>(&d,"shearBy"),"1");button(&d,"计算并绘图")->click();settle();
        require(!child<ShearChart>(&d,"shearChart")->result());require(child<QLabel>(&d,"shearMessage")->text().contains("连续"));
        child<NumberEdit>(&d,"shearBy")->clear();button(&d,"计算并绘图")->click();require(child<QLabel>(&d,"shearMessage")->text().contains("有效"));
        m.setSupport("N2","fixed");ShearDialog indeterminate(m);indeterminate.show();settle();require(!child<ShearChart>(&indeterminate,"shearChart")->result());require(child<QLabel>(&indeterminate,"shearMessage")->text().contains("超静定"));capture(&indeterminate,"shear-indeterminate.png");
    });
    test("toolbar shear action uses current model and prefilled coordinates",[]{
        MainWindow w(true);w.show();settle();action(w,"水平悬臂梁");settle();
        dialogAction([&]{action(w,"剪力图");},[](QDialog*dialog){
            auto*d=dynamic_cast<ShearDialog*>(dialog);require(d);close(child<NumberEdit>(d,"shearAx")->value(),0);close(child<NumberEdit>(d,"shearBx")->value(),6);
            auto*chart=child<ShearChart>(d,"shearChart");require(chart->result().has_value());close(chart->result()->valueAt(3),10);capture(d,"shear-from-main.png");d->reject();
        });
    });
    test("member property shear button opens its connected straight chain",[]{
        MainWindow w(true);w.show();settle();auto*c=static_cast<Canvas*>(w.findChild<QWidget*>("modelCanvas"));c->fit();
        QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,c->toScreen({1.5,4}).toPoint());settle();
        dialogAction([&]{button(&w,"查看剪力图")->click();},[](QDialog*dialog){
            auto*d=dynamic_cast<ShearDialog*>(dialog);require(d);close(child<NumberEdit>(d,"shearAx")->value(),0);close(child<NumberEdit>(d,"shearAy")->value(),4);close(child<NumberEdit>(d,"shearBx")->value(),6);close(child<NumberEdit>(d,"shearBy")->value(),4);
            require(child<ShearChart>(d,"shearChart")->result().has_value());d->reject();
        });
    });
    test("number field discovery excludes ordinary text editors without generated metadata",[]{
        QWidget parent;QLineEdit plain(&parent);NumberEdit number(0,-10000,10000,&parent);
        const auto fields=NumberEdit::findAll(&parent);
        require(fields.size()==1&&fields.first()==&number);
    });
    test("recording diagonal member renders all four endpoint coordinates",[]{
        MainWindow w(true);w.show();settle();
        dialogAction([&]{action(w,"新建");},[](QDialog*d){auto*name=qobject_cast<QInputDialog*>(d);require(name);name->setTextValue("坐标显示检查");name->accept();});
        dialogAction([&]{child<QPushButton>(&w,"preciseMember")->click();},[](QDialog*d){
            const auto fields=NumberEdit::findAll(d);require(fields.size()==4);
            type(fields[0],"0");type(fields[1],"0");type(fields[2],"34");type(fields[3],"30");accept(d);
        });
        require(saved().members.size()==1);close(saved().length("M1"),45.3431361950185);
        const QStringList names{"memberAx","memberAy","memberBx","memberBy"};
        const QStringList values{"0","0","34","30"};
        for(int i=0;i<names.size();++i){auto*field=child<NumberEdit>(&w,qPrintable(names[i]));require(field->text()==values[i]);numericVisible(field);}
        capture(&w,"recording-diagonal-visible.png");
        auto*by=child<NumberEdit>(&w,"memberBy");by->setFocus();
        QTest::keyClick(by,Qt::Key_A,Qt::ControlModifier);QTest::keyClicks(by,"29.5");
        require(by->text()=="29.5");numericVisible(by);capture(&w,"recording-diagonal-typing.png");
        QTest::mouseClick(button(&w,"更新杆件坐标"),Qt::LeftButton);settle();
        close(saved().node("N2").p.y(),29.5);numericVisible(child<NumberEdit>(&w,"memberBy"));
    });
    test("focused coordinate text paints while typing and commits on mouse click",[]{
        MainWindow w(true);w.show();settle();
        auto*c=static_cast<Canvas*>(w.findChild<QWidget*>("modelCanvas"));c->fit();
        QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,c->toScreen({0,2}).toPoint());settle();
        auto*ax=child<NumberEdit>(&w,"memberAx");ax->setFocus();
        QTest::keyClick(ax,Qt::Key_A,Qt::ControlModifier);
        QTest::keyClicks(ax,"-1.2345678");
        require(ax->text()=="-1.2345678");numericVisible(ax);
        capture(&w,"member-focused-typed.png");
        QTest::mouseClick(button(&w,"更新杆件坐标"),Qt::LeftButton);settle();
        close(saved().node("N1").p.x(),-1.2345678);
        require(child<NumberEdit>(&w,"memberAx")->text()=="-1.2345678");
        numericVisible(child<NumberEdit>(&w,"memberAx"));
    });
    test("coordinate text supports clipboard paste and keypad entry",[]{
        MainWindow w(true);w.show();settle();
        auto*c=static_cast<Canvas*>(w.findChild<QWidget*>("modelCanvas"));c->fit();
        QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,c->toScreen({0,0}).toPoint());settle();
        auto*x=child<NumberEdit>(&w,"nodeX");x->setFocus();
        QTest::keyClick(x,Qt::Key_A,Qt::ControlModifier);
        QApplication::clipboard()->setText("-2.375");QTest::keyClick(x,Qt::Key_V,Qt::ControlModifier);
        require(x->text()=="-2.375");numericVisible(x);
        auto*y=child<NumberEdit>(&w,"nodeY");y->setFocus();
        QTest::keyClick(y,Qt::Key_A,Qt::ControlModifier);
        QTest::keyClick(y,Qt::Key_1,Qt::KeypadModifier);
        QTest::keyClick(y,Qt::Key_Period,Qt::KeypadModifier);
        QTest::keyClick(y,Qt::Key_5,Qt::KeypadModifier);
        require(y->text()=="1.5");numericVisible(y);
        QTest::mouseClick(button(&w,"更新坐标"),Qt::LeftButton);settle();
        close(saved().node("N1").p.x(),-2.375);close(saved().node("N1").p.y(),1.5);
    });
    test("blank and out of range coordinates cannot silently update the model",[]{
        MainWindow w(true);w.show();settle();
        auto*c=static_cast<Canvas*>(w.findChild<QWidget*>("modelCanvas"));c->fit();
        QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,c->toScreen({0,0}).toPoint());settle();
        auto*x=child<NumberEdit>(&w,"nodeX");
        for(const auto&text:QStringList{"","10001","-"}){
            x->setText(text);bool warned=false;
            QTimer::singleShot(0,[&]{auto*d=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());warned=d&&d->text().contains("有效数字");if(d)d->accept();});
            button(&w,"更新坐标")->click();settle();require(warned);
            require(x==child<NumberEdit>(&w,"nodeX"));require(x->text()==text);
        }
        type(x,"-1.25");button(&w,"更新坐标")->click();settle();
        close(saved().node("N1").p.x(),-1.25);
    });
    test("typed coordinates save reopen and render the same values",[]{
        MainWindow w(true);w.show();settle();
        auto*c=static_cast<Canvas*>(w.findChild<QWidget*>("modelCanvas"));c->fit();
        QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,c->toScreen({0,0}).toPoint());settle();
        type(child<NumberEdit>(&w,"nodeX"),"-1.2345678");type(child<NumberEdit>(&w,"nodeY"),"0.625");
        button(&w,"更新坐标")->click();settle();
        QTemporaryDir output;const auto path=output.filePath("coordinates.json");
        dialogAction([&]{action(w,"保存");},[&](QDialog*d){auto*file=qobject_cast<QFileDialog*>(d);require(file);file->selectFile(path);QMetaObject::invokeMethod(file,"accept",Qt::DirectConnection);});
        MainWindow reopened(true);reopened.show();settle();
        dialogAction([&]{action(reopened,"打开 JSON");},[&](QDialog*d){auto*file=qobject_cast<QFileDialog*>(d);require(file);file->selectFile(path);QMetaObject::invokeMethod(file,"accept",Qt::DirectConnection);});
        auto*canvas=static_cast<Canvas*>(reopened.findChild<QWidget*>("modelCanvas"));
        QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,canvas->toScreen({-1.2345678,.625}).toPoint());settle();
        auto*x=child<NumberEdit>(&reopened,"nodeX"),*y=child<NumberEdit>(&reopened,"nodeY");
        require(x->text()=="-1.2345678"&&y->text()=="0.625");numericVisible(x);numericVisible(y);
        close(saved().node("N1").p.x(),-1.2345678);close(saved().node("N1").p.y(),.625);
        capture(&reopened,"node-reopened-coordinates.png");
    });
    test("dot decimal input is independent of the system numeric locale",[]{
        const auto original=QLocale();QLocale::setDefault(QLocale(QLocale::German));
        NumberEdit field(0,-10000,10000);field.show();settle();type(&field,"-12.375");
        bool valid=field.text()=="-12.375"&&field.hasAcceptableInput();
        const double value=field.value();QLocale::setDefault(original);
        require(valid);close(value,-12.375);
    });
    test("node coordinates paint zero and typed decimals before and after update",[]{
        MainWindow w(true);w.show();settle();
        auto*c=static_cast<Canvas*>(w.findChild<QWidget*>("modelCanvas"));c->fit();
        QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,c->toScreen({0,0}).toPoint());settle();
        numericVisible(child<NumberEdit>(&w,"nodeX"));
        numericVisible(child<NumberEdit>(&w,"nodeY"));
        type(child<NumberEdit>(&w,"nodeX"),"-1.25");
        type(child<NumberEdit>(&w,"nodeY"),"0.75");
        capture(&w,"node-typed-coordinates.png");
        button(&w,"更新坐标")->click();settle();
        close(saved().node("N1").p.x(),-1.25);close(saved().node("N1").p.y(),.75);
        close(child<NumberEdit>(&w,"nodeX")->value(),-1.25);
        close(child<NumberEdit>(&w,"nodeY")->value(),.75);
        numericVisible(child<NumberEdit>(&w,"nodeX"));
        numericVisible(child<NumberEdit>(&w,"nodeY"));
        capture(&w,"node-updated-coordinates.png");
    });
    test("read only load coordinates and selected digits stay readable",[]{
        MainWindow w(true);w.show();settle();
        dialogAction([&]{child<QPushButton>(&w,"precise_point")->click();},[](QDialog*d){
            auto*target=child<QComboBox>(d,"loadTarget");target->setCurrentIndex(target->findData("node:N2"));
            auto*x=child<NumberEdit>(d,"loadX"),*y=child<NumberEdit>(d,"loadY");
            require(x->isReadOnly()&&y->isReadOnly());numericVisible(x);numericVisible(y);
            close(x->value(),0);close(y->value(),4);
            auto*fy=child<NumberEdit>(d,"loadFy");type(fy,"-12.5");
            fy->setFocus();QTest::keyClick(fy,Qt::Key_A,Qt::ControlModifier);
            auto*editor=fy;require(editor->hasSelectedText());
            const auto palette=editor->palette();
            require(std::abs(qGray(palette.color(QPalette::HighlightedText).rgb())-qGray(palette.color(QPalette::Highlight).rgb()))>80,"selected digits lack contrast");
            capture(d,"node-load-selected-digits.png");accept(d);
        });
        close(saved().loads[0].fy,-12.5);
    });
    test("canvas member drag commits both endpoints once",[]{auto m=Model::example("loaded");Canvas c(&m);c.selectionTarget="geometry";c.resize(800,600);c.show();settle();c.fit();int count=0;c.onMoveMember=[&](QString id,QPointF delta){++count;m.moveMember(id,delta);};drag(c,{3,0},{4,1});require(count==1);close(m.node("N1").p.x(),1);close(m.node("N2").p.y(),1);close(m.position(m.loads[0]).x(),3.35);});
    test("canvas click selects without changing geometry",[]{auto m=Model::example("beam");auto before=m.toJson();Canvas c(&m);c.resize(800,600);c.show();settle();c.fit();Selection s;c.onSelect=[&](Selection value){s=value;};c.onMoveMember=[&](QString,QPointF){throw std::runtime_error("unexpected move");};QTest::mouseClick(&c,Qt::LeftButton,Qt::NoModifier,c.toScreen({3,0}).toPoint());require(s.type=="member"&&s.id=="M1");require(m.toJson()==before);});
    test("snap translation preserves off grid member length",[]{Model m;m.addMember({.13,.27},{3.13,4.27});Canvas c(&m);c.resize(800,600);c.show();settle();c.fit();c.onMoveMember=[&](QString id,QPointF delta){m.moveMember(id,delta);};drag(c,{1.63,2.27},{2.25,2.99});close(m.length("M1"),5);close(m.node("N1").p.x(),.63);close(m.node("N1").p.y(),.77);});
    test("node drag and Escape cancel preserve behavior",[]{auto m=Model::example("beam");Canvas c(&m);c.resize(800,600);c.show();settle();c.fit();int calls=0;c.onMove=[&](QString id,QPointF p){++calls;m.moveNode(id,p);};drag(c,{6,0},{6,1});close(m.node("N2").p.y(),1);require(calls==1);auto before=m.toJson();auto a=c.toScreen({3,.5}),b=c.toScreen({4,1.5});QTest::mousePress(&c,Qt::LeftButton,Qt::NoModifier,a.toPoint());QMouseEvent move(QEvent::MouseMove,b,c.mapToGlobal(b.toPoint()),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(&c,&move);QTest::keyClick(&c,Qt::Key_Escape);QTest::mouseRelease(&c,Qt::LeftButton,Qt::NoModifier,b.toPoint());require(m.toJson()==before);});
    test("member coordinates can be typed and undone in main window",[]{MainWindow w(true);w.show();settle();auto*c=static_cast<Canvas*>(w.findChild<QWidget*>("modelCanvas"));c->fit();QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,c->toScreen({0,2}).toPoint());settle();type(child<NumberEdit>(&w,"memberAx"),"1.25");type(child<NumberEdit>(&w,"memberAy"),"0.75");type(child<NumberEdit>(&w,"memberBx"),"1.25");type(child<NumberEdit>(&w,"memberBy"),"4.75");button(&w,"更新杆件坐标")->click();settle();auto m=saved();close(m.node("N1").p.x(),1.25);close(m.node("N2").p.y(),4.75);undo(w);m=saved();close(m.node("N1").p.x(),0);close(m.node("N2").p.y(),4);});
    test("main window member drag participates in undo and redo",[]{MainWindow w(true);w.show();settle();auto*c=static_cast<Canvas*>(w.findChild<QWidget*>("modelCanvas"));c->fit();drag(*c,{0,2},{1,3});auto m=saved();close(m.node("N1").p.x(),1);close(m.node("N2").p.y(),5);undo(w);m=saved();close(m.node("N1").p.x(),0);for(auto*a:w.findChildren<QAction*>())if(a->text()=="重做")a->trigger();settle();m=saved();close(m.node("N2").p.y(),5);});
    test("numeric member entry accepts arbitrary endpoint coordinates",[]{MainWindow w(true);w.show();settle();dialogAction([&]{child<QPushButton>(&w,"preciseMember")->click();},[](QDialog*d){auto fields=NumberEdit::findAll(d);require(fields.size()==4);type(fields[0],"8.13");type(fields[1],"1.27");type(fields[2],"11.13");type(fields[3],"5.27");accept(d);});auto m=saved();close(m.length("M5"),5);close(m.node("N6").p.x(),8.13);});
    test("numeric moment coordinate entry and existing moment editing",[]{MainWindow w(true);w.show();settle();dialogAction([&]{child<QPushButton>(&w,"precise_moment")->click();},[](QDialog*d){child<QComboBox>(d,"loadPositionMode")->setCurrentIndex(1);type(child<NumberEdit>(d,"loadX"),"0");type(child<NumberEdit>(d,"loadY"),"2.35");type(child<NumberEdit>(d,"loadMz"),"-12.5");accept(d);});auto m=saved();require(m.loads.size()==1);close(m.loads[0].mz,-12.5);close(m.position(m.loads[0]).y(),2.35);dialogAction([&]{button(&w,"编辑集中力偶")->click();},[](QDialog*d){type(child<NumberEdit>(d,"loadDistance"),"1.125");type(child<NumberEdit>(d,"loadMz"),"7.25");accept(d);});m=saved();require(m.loads.size()==1);close(m.position(m.loads[0]).y(),1.125);close(m.loads[0].mz,7.25);});
    test("switching load position input mode preserves edited position",[]{MainWindow w(true);w.show();settle();dialogAction([&]{child<QPushButton>(&w,"precise_moment")->click();},[](QDialog*d){type(child<NumberEdit>(d,"loadDistance"),"1.375");auto*mode=child<QComboBox>(d,"loadPositionMode");mode->setCurrentIndex(1);close(child<NumberEdit>(d,"loadY")->value(),1.375);type(child<NumberEdit>(d,"loadY"),"2.625");mode->setCurrentIndex(0);close(child<NumberEdit>(d,"loadDistance")->value(),2.625);accept(d);});close(saved().position(saved().loads[0]).y(),2.625);});
    test("numeric force and uniform load allow choosing member and range",[]{MainWindow w(true);w.show();settle();dialogAction([&]{child<QPushButton>(&w,"precise_point")->click();},[](QDialog*d){auto*target=child<QComboBox>(d,"loadTarget");target->setCurrentIndex(target->findData("member:M2"));type(child<NumberEdit>(d,"loadDistance"),"1.3");type(child<NumberEdit>(d,"loadFx"),"3");type(child<NumberEdit>(d,"loadFy"),"-9");accept(d);});dialogAction([&]{child<QPushButton>(&w,"precise_uniform")->click();},[](QDialog*d){auto*target=child<QComboBox>(d,"loadTarget");target->setCurrentIndex(target->findData("member:M2"));child<QComboBox>(d,"loadPositionMode")->setCurrentIndex(1);type(child<NumberEdit>(d,"loadX"),"0.5");type(child<NumberEdit>(d,"loadY"),"4");type(child<NumberEdit>(d,"loadEndX"),"2.25");type(child<NumberEdit>(d,"loadEndY"),"4");type(child<NumberEdit>(d,"loadFy"),"-2.5");accept(d);});auto m=saved();require(m.loads.size()==2);close(m.position(m.loads[0]).x(),1.3);close(m.loads[0].fx,3);close(m.loads[1].start,.5/3);close(m.loads[1].end,2.25/3);close(m.loads[1].qy,-2.5);});
    test("off member coordinate rejects without changing loads",[]{MainWindow w(true);w.show();settle();bool rejected=false;dialogAction([&]{child<QPushButton>(&w,"precise_moment")->click();},[&](QDialog*d){child<QComboBox>(d,"loadPositionMode")->setCurrentIndex(1);type(child<NumberEdit>(d,"loadX"),"1");type(child<NumberEdit>(d,"loadY"),"2");QTimer::singleShot(0,[&,d]{auto*warning=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());rejected=warning&&warning->text().contains("不在选定杆件");if(warning)warning->accept();QTimer::singleShot(50,d,&QDialog::reject);});accept(d);});require(rejected);});
    test("hinge moment requires choosing a member end",[]{MainWindow w(true);w.show();settle();dialogAction([&]{child<QPushButton>(&w,"precise_moment")->click();},[](QDialog*d){auto*target=child<QComboBox>(d,"loadTarget");target->setCurrentIndex(target->findData("node:N3"));auto*hinge=child<QComboBox>(d,"hingeEnd");hinge->setCurrentIndex(hinge->findData("M3"));type(child<NumberEdit>(d,"loadMz"),"-6");accept(d);});auto m=saved();require(m.loads.size()==1&&m.loads[0].nodeId.isEmpty()&&m.loads[0].memberId=="M3");close(m.loads[0].t,0);});
    test("fixed wall direction edits persist and undo",[]{MainWindow w(true);w.show();settle();auto*c=static_cast<Canvas*>(w.findChild<QWidget*>("modelCanvas"));c->fit();QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,c->toScreen({0,0}).toPoint());settle();auto*support=child<QComboBox>(&w,"supportConstraint");support->setCurrentIndex(support->findData("fixed"));settle();auto*direction=child<QComboBox>(&w,"supportDirection");direction->setCurrentIndex(direction->findData("left"));settle();auto m=saved();require(m.node("N1").support=="fixed"&&m.node("N1").supportDirection=="left");undo(w);require(saved().node("N1").supportDirection=="down");});
    test("numeric support and model save open retain fixed direction",[]{
        MainWindow w(true);w.show();settle();
        dialogAction([&]{button(&w,"数值设置支座")->click();},[](QDialog*d){auto boxes=d->findChildren<QComboBox*>();require(boxes.size()==3);boxes[0]->setCurrentIndex(boxes[0]->findData("N1"));boxes[1]->setCurrentIndex(boxes[1]->findData("fixed"));boxes[2]->setCurrentIndex(boxes[2]->findData("left"));accept(d);});
        auto expected=saved().toJson();QTemporaryDir output;QString path=output.filePath("roundtrip.json");
        dialogAction([&]{action(w,"保存");},[&](QDialog*d){auto*file=qobject_cast<QFileDialog*>(d);require(file);file->selectFile(path);QMetaObject::invokeMethod(file,"accept",Qt::DirectConnection);});
        QFile f(path);require(f.open(QIODevice::ReadOnly));require(QJsonDocument::fromJson(f.readAll()).object()==expected);
        MainWindow reopened(true);reopened.show();settle();
        dialogAction([&]{action(reopened,"打开 JSON");},[&](QDialog*d){auto*file=qobject_cast<QFileDialog*>(d);require(file);file->selectFile(path);QMetaObject::invokeMethod(file,"accept",Qt::DirectConnection);});
        require(saved().toJson()==expected);
    });
    test("selected half automatically opens the whole hinged numeric beam",[]{
        const auto m=Model::example("chain_numeric");const auto before=m.toJson();ShearDialog d(m,"M2",nullptr,true);d.show();settle();
        require(child<QComboBox>(&d,"shearMember")->currentData().toString().startsWith("chain:"));auto*moment=child<MomentChart>(&d,"momentChart");require(moment->result().has_value());close(moment->result()->shear.length,4);close(moment->result()->valueAt(0),-14);close(moment->result()->valueAt(3),5);close(moment->result()->valueAt(2,false),0);close(moment->result()->valueAt(2,true),0);
        const auto info=child<QLabel>(&d,"diagramQueryPath")->text();require(info.contains("M1 [0 → 2]")&&info.contains("M2 [2 → 4]")&&info.contains("内铰 N2：s=2"));hingeBoundaryPainted(moment);capture(&d,"chain-numeric-moment.png");
        child<QTabWidget>(&d,"shearTabs")->setCurrentIndex(0);settle();auto*shear=child<ShearChart>(&d,"shearChart");hingeBoundaryPainted(shear);close(shear->result()->valueAt(0),9);close(shear->result()->valueAt(3,false),5);close(shear->result()->valueAt(3,true),-5);capture(&d,"chain-numeric-shear.png");require(m.toJson()==before);
    });
    test("quick range switch recomputes whole and individual diagrams immediately",[]{
        ShearDialog d(Model::example("chain_numeric"),"M1",nullptr,true);d.show();settle();auto*selector=child<QComboBox>(&d,"shearMember");auto*chart=child<MomentChart>(&d,"momentChart");selector->setCurrentIndex(selector->findData("M2"));settle();require(chart->result().has_value());close(chart->result()->shear.length,2);close(chart->result()->valueAt(1),5);require(chart->result()->shear.boundaries.isEmpty());require(child<QLabel>(&d,"diagramQueryPath")->text().contains("M2 [0 → 2]"));
        selector->setCurrentIndex(selector->findData("chain:0"));settle();close(chart->result()->shear.length,4);require(chart->result()->shear.spans.size()==2);close(chart->result()->valueAt(0),-14);
    });
    test("symbolic whole beam keeps cumulative axis and numeric preview",[]{
        ShearDialog d(Model::example("chain_symbolic"),"M2",nullptr,true);d.show();settle();auto*page=child<SymbolicChartPage>(&d,"symbolMomentPage");require(page->result().has_value());require(page->combinedCurve()->distanceText(4)=="4*a"&&page->combinedCurve()->valueText(2)=="0");const auto info=child<QLabel>(&d,"diagramQueryPath")->text();require(info.contains("M2 [2*a → 4*a]")&&info.contains("s=2*a"));hingeBoundaryPainted(page->combinedCurve());capture(&d,"chain-symbolic-moment.png");
        auto*tabs=child<QTabWidget>(&d,"shearTabs");tabs->setCurrentIndex(6);settle();type(child<NumberEdit>(&d,"parameter_F"),"10");type(child<NumberEdit>(&d,"parameter_q"),"2");type(child<NumberEdit>(&d,"parameter_a"),"3");button(&d,"代入并绘图")->click();settle();auto*numeric=child<MomentChart>(&d,"momentChart");require(numeric->result().has_value());close(numeric->result()->shear.length,12);close(numeric->result()->valueAt(0),-66);close(numeric->result()->valueAt(9),15);require(child<QLabel>(&d,"diagramQueryPath")->text().contains("s=6"));hingeBoundaryPainted(numeric);capture(&d,"chain-symbolic-preview.png");
        button(&d,"显示符号图")->click();settle();require(child<QLabel>(&d,"diagramQueryPath")->text().contains("s=2*a"));require(page->combinedCurve()->distanceText(4)=="4*a");
    });
    test("partial and reversed manual ranges retain their actual joint positions",[]{
        ShearDialog d(Model::example("chain_numeric"),"M2",nullptr,true);d.show();settle();auto*info=child<QLabel>(&d,"diagramQueryPath");type(child<NumberEdit>(&d,"shearAx"),"1");require(info->text().isEmpty());type(child<NumberEdit>(&d,"shearBx"),"3");button(&d,"计算并绘图")->click();settle();auto*chart=child<MomentChart>(&d,"momentChart");require(chart->result().has_value());close(chart->result()->shear.length,2);require(info->text().contains("内铰 N2：s=1"));
        type(child<NumberEdit>(&d,"shearAx"),"3");type(child<NumberEdit>(&d,"shearBx"),"1");button(&d,"计算并绘图")->click();settle();require(chart->result().has_value());require(info->text().indexOf("M2")<info->text().indexOf("M1"));close(chart->result()->valueAt(1,false),0);close(chart->result()->valueAt(1,true),0);
    });
    test("unstable hinged beam is not changed into a rigid beam by whole view",[]{
        auto m=Model::example("beam");auto hinge=m.split("M1",{3,0});m.toggleHinge(hinge);const auto before=m.toJson();ShearDialog d(m,"M2",nullptr,true);d.show();settle();require(!child<MomentChart>(&d,"momentChart")->result());require(child<QLabel>(&d,"shearMessage")->text().contains("机构"));require(m.toJson()==before);
    });
    test("member property whole diagram button opens both hinged members",[]{
        MainWindow w(true);w.show();settle();action(w,"铰接组合梁 · 数值");settle();auto*tree=child<QTreeWidget>(&w,"modelTree");tree->setCurrentItem(tree->findItems("M2",Qt::MatchExactly|Qt::MatchRecursive).first());settle();capture(&w,"chain-model-properties.png");dialogAction([&]{child<QPushButton>(&w,"memberChainDiagram")->click();},[](QDialog*d){auto*chart=child<MomentChart>(d,"momentChart");require(chart->result().has_value());close(chart->result()->shear.length,4);require(chart->result()->shear.spans.size()==2);require(child<QTabWidget>(d,"shearTabs")->currentIndex()==1);d->reject();});
    });
    test("numeric axial diagram paints tension compression and the real hinge",[]{
        ShearDialog d(Model::example("axial_numeric"),"M2",nullptr,false,true);d.show();settle();auto*chart=child<ShearChart>(&d,"axialChart");require(child<QTabWidget>(&d,"shearTabs")->currentIndex()==7&&chart->result().has_value());close(chart->result()->length,4);close(chart->result()->valueAt(0),8);close(chart->result()->valueAt(3,false),4);close(chart->result()->valueAt(3,true),-2);painted(chart,true,true);hingeBoundaryPainted(chart);require(child<QLabel>(&d,"shearSummary")->text().contains("|N|=8"));auto*table=child<QTableWidget>(&d,"axialStations");bool jump=false;for(int i=0;i<table->rowCount();++i)if(table->item(i,0)->text()=="3")jump=table->item(i,3)->text()=="4"&&table->item(i,4)->text()=="-2";require(jump);capture(&d,"axial-numeric.png");
    });
    test("symbolic axial page retains full force sums and cumulative symbolic distances",[]{
        ShearDialog d(Model::example("axial_symbolic"),"M2",nullptr,false,true);d.show();settle();auto*page=child<SymbolicChartPage>(&d,"symbolAxialPage");require(page->result().has_value());auto*curve=page->combinedCurve();require(curve->isVisible()&&curve->distanceText(4)=="4*a");require(curve->valueText(3,false)=="F - P"&&curve->valueText(3,true)=="-P");require(child<QTableWidget>(&d,"symbolicFormulas")->columnCount()==6);require(!child<QTableWidget>(&d,"symbolicFormulas")->item(0,5)->text().isEmpty());painted(curve,true,true);hingeBoundaryPainted(curve);capture(&d,"axial-symbolic.png");
    });
    test("axial numeric preview scales lengths and returns to the symbolic page",[]{
        const auto model=Model::example("axial_symbolic");const auto saved=model.toJson();ShearDialog d(model,"M1",nullptr,false,true);d.show();settle();auto*tabs=child<QTabWidget>(&d,"shearTabs");tabs->setCurrentIndex(6);settle();for(const auto&pair:QVector<QPair<QString,QString>>{{"a","3"},{"p","2"},{"F","6"},{"P","2"}})type(child<NumberEdit>(&d,qPrintable("parameter_"+pair.first)),pair.second);button(&d,"代入并绘图")->click();settle();auto*chart=child<ShearChart>(&d,"axialChart");require(tabs->currentIndex()==7&&chart->result().has_value());close(chart->result()->length,12);close(chart->result()->valueAt(0),16);close(chart->result()->valueAt(9,false),4);close(chart->result()->valueAt(9,true),-2);capture(&d,"axial-preview.png");button(&d,"显示符号图")->click();settle();require(!chart->result());require(child<SymbolicChartPage>(&d,"symbolAxialPage")->combinedCurve()->distanceText(4)=="4*a");require(model.toJson()==saved);
    });
    test("axial formatting preserves references component choice and current tab",[]{
        FormatGuard guard;ShearDialog d(Model::example("axial_symbolic"),{},nullptr,false,true);d.show();settle();auto*page=child<SymbolicChartPage>(&d,"symbolAxialPage");page->setReferenceValues({{"a",3},{"p",2},{"F",6},{"P",2}});auto*selector=child<QComboBox>(&d,"symbolAxialSelector");selector->setCurrentIndex(selector->findData(0));const int rows=child<QTableWidget>(&d,"axialStations")->rowCount();dialogAction([&]{child<QPushButton>(&d,"analysisDisplayPrecision")->click();},[](QDialog*settings){child<QSpinBox>(settings,"decimalPlaces")->setValue(2);child<QCheckBox>(settings,"preferSimpleFractions")->setChecked(false);accept(settings);});require(child<QTabWidget>(&d,"shearTabs")->currentIndex()==7);require(page->referenceValues().value("a")==3&&selector->currentData().toInt()==0);require(child<QTableWidget>(&d,"axialStations")->rowCount()==rows);
    });
    test("toolbar axial action uses the current model and opens axial results",[]{
        MainWindow w(true);w.show();settle();action(w,"轴力示例 · 受拉与受压");settle();dialogAction([&]{action(w,"轴力图");},[](QDialog*d){require(child<QTabWidget>(d,"shearTabs")->currentIndex()==7);auto*chart=child<ShearChart>(d,"axialChart");require(chart->result().has_value());close(chart->result()->valueAt(0),8);d->reject();});
    });
    test("member axial button includes both collinear hinged members",[]{
        MainWindow w(true);w.show();settle();action(w,"轴力示例 · 符号整段");settle();auto*tree=child<QTreeWidget>(&w,"modelTree");tree->setCurrentItem(tree->findItems("M2",Qt::MatchExactly|Qt::MatchRecursive).first());settle();dialogAction([&]{child<QPushButton>(&w,"memberAxial")->click();},[](QDialog*d){require(child<QTabWidget>(d,"shearTabs")->currentIndex()==7);auto*page=child<SymbolicChartPage>(d,"symbolAxialPage");require(page->result()->spans.size()==2);require(page->combinedCurve()->distanceText(4)=="4*a");d->reject();});
    });
    test("invalid query clears numeric and symbolic axial results",[]{
        ShearDialog d(Model::example("axial_symbolic"),{},nullptr,false,true);d.show();settle();type(child<NumberEdit>(&d,"shearBy"),"1");require(!child<SymbolicChartPage>(&d,"symbolAxialPage")->result());require(child<QTableWidget>(&d,"axialStations")->rowCount()==0);button(&d,"计算并绘图")->click();settle();require(!child<ShearChart>(&d,"axialChart")->result());require(child<QLabel>(&d,"shearMessage")->text().contains("连续"));
    });
    test("member couple arc is centered at application point and remains editable",[]{
        auto m=Model::example("beam");Load l;l.type="moment";l.memberId="M1";l.t=.4;m.addLoad(l);Canvas c(&m);c.resize(800,600);c.show();settle();c.fit();settle();require(c.momentMarks().size()==1);auto mark=c.momentMarks().first();close(Model::distance(mark.center,c.toScreen(m.position(m.loads[0]))),0);const auto arc=mark.center+QPointF(-mark.radius/std::sqrt(2.),-mark.radius/std::sqrt(2.));const auto hit=c.hit(arc);require(hit.type=="load"&&hit.id==m.loads[0].id);bool edited=false;c.onEdit=[&](Selection s){edited=s.type=="load"&&s.id==m.loads[0].id;};QTest::mouseDClick(&c,Qt::LeftButton,Qt::NoModifier,arc.toPoint());settle();require(edited);capture(&c,"couple-at-member-point.png");
    });
    test("node and coincident couples share their exact real center",[]{
        auto m=Model::example("beam");Load l;l.type="moment";l.nodeId="N2";m.addLoad(l);l.mz=-8;m.addLoad(l);Canvas c(&m);c.resize(800,600);c.show();settle();c.fit();settle();require(c.momentMarks().size()==2);for(const auto&mark:c.momentMarks())close(Model::distance(mark.center,c.toScreen(m.node("N2").p)),0);require(c.momentMarks()[0].radius<c.momentMarks()[1].radius);capture(&c,"couples-at-node.png");
    });
    test("couple center follows member movement and zoom without changing its load",[]{
        auto m=Model::example("beam");Load l;l.type="moment";l.memberId="M1";l.t=.4;m.addLoad(l);Canvas c(&m);c.resize(800,600);c.show();settle();c.fit();c.onMoveMember=[&](QString id,QPointF delta){m.moveMember(id,delta);};drag(c,{3,0},{4,1});settle();c.zoom(1.5);settle();require(c.momentMarks().size()==1);close(Model::distance(c.momentMarks()[0].center,c.toScreen(m.position(m.loads[0]))),0);close(m.loads[0].t,.4);close(m.loads[0].mz,10);
    });
    test("force at a member overlap is selected and dragged without moving the member",[]{
        auto m=Model::example("symbol_point");Canvas c(&m);c.snap=false;c.resize(800,600);c.show();settle();c.fit();settle();const QJsonValue nodes=m.toJson()["nodes"];require(c.hit(c.toScreen({3,0})).type=="load");int calls=0;c.onMoveLoad=[&](QString id,QString bar,double t){++calls;m.moveLoad(id,bar,t);};drag(c,{3,0},{4,0});require(calls==1);close(m.position(m.loads[0]).x(),4);require(m.toJson()["nodes"]==nodes&&m.loads[0].componentText("fy")=="-F");capture(&c,"drag-force-overlap.png");
    });
    test("grabbing an arrow shaft preserves the application point offset",[]{
        auto m=Model::example("symbol_point");Canvas c(&m);c.snap=false;c.resize(800,600);c.show();settle();c.fit();settle();c.onMoveLoad=[&](QString id,QString bar,double t){m.moveLoad(id,bar,t);};const auto start=c.toWorld(c.toScreen({3,0})+QPointF(0,-40));drag(c,start,start+QPointF(1,0));close(m.position(m.loads[0]).x(),4);close(m.position(m.loads[0]).y(),0);
    });
    test("couple application point can be dragged along the rod",[]{
        auto m=Model::example("moment_couple");Canvas c(&m);c.snap=false;c.resize(800,600);c.show();settle();c.fit();settle();c.onMoveLoad=[&](QString id,QString bar,double t){m.moveLoad(id,bar,t);};drag(c,{3,0},{4,0});settle();capture(&c,"drag-couple.png");const double x=m.position(m.loads[0]).x(),mz=m.loads[0].mz,distance=Model::distance(c.momentMarks()[0].center,c.toScreen({4,0}));require(std::abs(x-4)<1e-6&&std::abs(mz-12)<1e-6&&distance<1e-6,qPrintable(QString("couple x=%1 mz=%2 marker error=%3").arg(x).arg(mz).arg(distance)));
    });
    test("couple dropped exactly at a hinge retains its original member side",[]{
        auto m=Model::example("chain_numeric");Load l;l.type="moment";l.memberId="M1";l.t=.5;l.mz=8;const auto id=m.addLoad(l);Canvas c(&m);c.snap=false;c.resize(800,600);c.show();settle();c.fit();settle();c.onMoveLoad=[&](QString load,QString bar,double t){m.moveLoad(load,bar,t);};drag(c,{1,0},{2,0});require(m.load(id).memberId=="M1");close(m.load(id).t,1);const auto result=MomentSolver::calculate(m,{0,0},{4,0});close(result.valueAt(2,false),8);close(result.valueAt(2,true),0);
    });
    test("uniform bracket drag translates its interval while retaining length",[]{
        auto m=Model::example("beam");Load q;q.type="uniform";q.memberId="M1";q.start=1./6;q.end=.5;q.qy=-2;const auto id=m.addLoad(q);Canvas c(&m);c.snap=false;c.resize(800,600);c.show();settle();c.fit();settle();c.onMoveLoad=[&](QString load,QString bar,double t){m.moveLoad(load,bar,t);};drag(c,{2,.5},{3,.5});close(m.load(id).start,1./3);close(m.load(id).end,2./3);close(m.load(id).qy,-2);capture(&c,"drag-uniform.png");
    });
    test("nodal force is moved instead of its underlying endpoint",[]{
        auto m=Model::example("cantilever_h");Canvas c(&m);c.snap=false;c.resize(800,600);c.show();settle();c.fit();settle();c.onMoveLoad=[&](QString id,QString bar,double t){m.moveLoad(id,bar,t);};c.onMove=[](QString,QPointF){throw std::runtime_error("node moved instead of force");};drag(c,{6,0},{4,0});close(m.length("M1"),6);close(m.position(m.loads[0]).x(),4);require(m.loads[0].nodeId.isEmpty());
    });
    test("a force can transfer to another member without changing direction",[]{
        auto m=Model::example("symbol_point");m.addMember({0,2},{6,2});Canvas c(&m);c.snap=false;c.resize(800,600);c.show();settle();c.fit();settle();c.onMoveLoad=[&](QString id,QString bar,double t){m.moveLoad(id,bar,t);};drag(c,{3,0},{4,2});require(m.loads[0].memberId=="M2"&&m.loads[0].componentText("fy")=="-F");close(m.position(m.loads[0]).x(),4);close(m.position(m.loads[0]).y(),2);
    });
    test("empty drop and Escape both cancel load movement atomically",[]{
        auto m=Model::example("symbol_point");const auto before=m.toJson();Canvas c(&m);c.snap=false;c.resize(800,600);c.show();settle();c.fit();settle();int calls=0;c.onMoveLoad=[&](QString,QString,double){++calls;};drag(c,{3,0},{4,2});require(calls==0&&m.toJson()==before);const auto a=c.toScreen({3,0}),b=c.toScreen({4,0});QTest::mousePress(&c,Qt::LeftButton,Qt::NoModifier,a.toPoint());QMouseEvent move(QEvent::MouseMove,b,c.mapToGlobal(b.toPoint()),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(&c,&move);settle();require(m.toJson()==before);QTest::keyClick(&c,Qt::Key_Escape);QTest::mouseRelease(&c,Qt::LeftButton,Qt::NoModifier,b.toPoint());require(calls==0&&m.toJson()==before);
    });
    test("Tab cycles coincident forces and Alt selects the underlying rod",[]{
        auto m=Model::example("symbol_point");auto second=m.loads[0];second.id.clear();second.setComponent("fy",QString("-P"));m.addLoad(second);Canvas c(&m);c.resize(800,600);c.show();settle();c.fit();settle();Selection selected;c.onSelect=[&](Selection s){selected=s;};const auto at=c.toScreen({3,0}).toPoint();QTest::mouseClick(&c,Qt::LeftButton,Qt::NoModifier,at);require(selected.type=="load"&&selected.id=="P2");QTest::keyClick(&c,Qt::Key_Tab);settle();require(selected.type=="load"&&selected.id=="P1");QTest::keyClick(&c,Qt::Key_Tab);settle();require(selected.type=="member");QTest::mouseClick(&c,Qt::LeftButton,Qt::AltModifier,at);require(selected.type=="member");
    });
    test("selection priority control exposes both force and underlying geometry",[]{
        MainWindow w(true);w.show();settle();action(w,"弯矩示例 · 简支梁集中力");settle();auto*c=child<Canvas>(&w,"modelCanvas");c->fit();auto*target=child<QComboBox>(&w,"selectionPriority");target->setCurrentIndex(target->findData("geometry"));QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,c->toScreen({3,0}).toPoint());settle();require(child<NumberEdit>(&w,"memberBx")->isVisible());target->setCurrentIndex(target->findData("loads"));QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,c->toScreen({3,0}).toPoint());settle();require(child<QLabel>(&w,"loadEndDistances")->isVisible());capture(&w,"selection-priority.png");
    });
    test("main window force movement is saved and participates in one undo and redo",[]{
        MainWindow w(true);w.show();settle();action(w,"弯矩示例 · 简支梁集中力");settle();auto*c=child<Canvas>(&w,"modelCanvas");c->snap=false;c->fit();drag(*c,{3,0},{4,0});close(saved().position(saved().loads[0]).x(),4);close(saved().length("M1"),6);require(child<QLabel>(&w,"loadEndDistances")->text().contains("4 m"));undo(w);close(saved().position(saved().loads[0]).x(),3);action(w,"重做");settle();close(saved().position(saved().loads[0]).x(),4);capture(&w,"force-drag-saved.png");
    });
    test("custom L and numeric meter views use one geometry and editable conversion",[]{
        MainWindow w(true);w.show();settle();action(w,"简支梁");settle();coordinates(w,false,"L",2);auto*tree=child<QTreeWidget>(&w,"modelTree");tree->setCurrentItem(tree->findItems("M1",Qt::MatchExactly|Qt::MatchRecursive).first());settle();require(child<NumberEdit>(&w,"memberBx")->text()=="3*L");capture(&w,"coordinates-symbolic-L.png");dialogAction([&]{child<QComboBox>(&w,"coordinateMode")->setCurrentIndex(0);},[](QDialog*d){accept(d);});settle();require(child<NumberEdit>(&w,"memberBx")->text()=="6");type(child<NumberEdit>(&w,"memberBx"),"8");button(&w,"更新杆件坐标")->click();settle();close(saved().length("M1"),4);capture(&w,"coordinates-numeric-L.png");dialogAction([&]{child<QComboBox>(&w,"coordinateMode")->setCurrentIndex(1);},[](QDialog*d){accept(d);});settle();require(child<NumberEdit>(&w,"memberBx")->text()=="4*L");
    });
    test("numeric coordinate view computes internal forces in actual meters",[]{
        MainWindow w(true);w.show();settle();action(w,"符号杆长 · 4*a 集中力");settle();coordinates(w,true,"a",2);require(saved().numericCoordinates);dialogAction([&]{action(w,"弯矩图");},[](QDialog*d){require(child<NumberEdit>(d,"shearBx")->text()=="8");auto*curve=child<SymbolicChartPage>(d,"symbolMomentPage")->combinedCurve();require(curve->distanceText(8)=="8"&&curve->valueText(4)=="2*F");capture(d,"coordinate-numeric-analysis.png");d->reject();});
    });
    test("force position editor uses meters in numeric view and preserves canonical geometry",[]{
        MainWindow w(true);w.show();settle();action(w,"符号杆长 · 4*a 集中力");settle();coordinates(w,true,"a",2);dialogAction([&]{child<QPushButton>(&w,"precise_point")->click();},[](QDialog*d){require(child<NumberEdit>(d,"loadDistance")->text()=="4");type(child<NumberEdit>(d,"loadDistance"),"6");type(child<NumberEdit>(d,"loadFy"),"-P");accept(d);});const auto model=saved();close(model.position(model.loads.last()).x(),3);close(model.analysisModel().position(model.loads.last()).x(),6);
    });
    test("coordinate mode and reference survive file save reopen and switch back",[]{
        MainWindow w(true);w.show();settle();action(w,"简支梁");settle();coordinates(w,false,"b",2);coordinates(w,true,"b",2);QTemporaryDir output;const auto path=output.filePath("coordinate_modes.json");dialogAction([&]{action(w,"保存");},[&](QDialog*d){auto*f=qobject_cast<QFileDialog*>(d);require(f);f->selectFile(path);QMetaObject::invokeMethod(f,"accept",Qt::DirectConnection);});MainWindow reopened(true);reopened.show();settle();dialogAction([&]{action(reopened,"打开 JSON");},[&](QDialog*d){auto*f=qobject_cast<QFileDialog*>(d);require(f);f->selectFile(path);QMetaObject::invokeMethod(f,"accept",Qt::DirectConnection);});require(saved().numericCoordinates&&saved().lengthParameter=="b"&&saved().lengthReference==2);require(child<QComboBox>(&reopened,"coordinateMode")->currentIndex()==0);coordinates(reopened,false,"b",2);require(saved().symbolicCoordinates());auto*tree=child<QTreeWidget>(&reopened,"modelTree");tree->setCurrentItem(tree->findItems("M1",Qt::MatchExactly|Qt::MatchRecursive).first());settle();require(child<NumberEdit>(&reopened,"memberBx")->text()=="3*b");
    });
    test("numeric coordinate view snaps force movement by half a meter",[]{
        auto m=Model::example("symbol_point");m.setCoordinateOptions(true,"L",2);Canvas c(&m);c.resize(800,600);c.show();settle();c.fit();settle();c.onMoveLoad=[&](QString id,QString bar,double t){m.moveLoad(id,bar,t);};drag(c,{1.5,0},{1.72,0});close(m.position(m.loads[0]).x(),1.75);require(m.distanceText(m.position(m.loads[0]).x())=="3.5");
    });
    test("numeric geometry fields retain full coefficient precision",[]{
        NumberEdit field(0,-10000,10000);field.enableGeometry("L",true,3);field.setValue(1.23456789123456);close(field.value(),1.23456789123456);require(field.text()==DisplayFormat::input(1.23456789123456*3));
    });
    test("free-body diagram paints actual member loads and distinct joint actions",[]{
        FreeBodyDialog d(Model::example("moment_point"));d.show();settle();auto*view=child<FreeBodyView>(&d,"freeBodyView");require(view->body().has_value()&&view->body()->solved&&view->body()->equilibrium);close(view->body()->ends.ay.constantValue(),5);require(view->glyphs().size()==3);painted(view,true,true);require(child<QTableWidget>(&d,"freeBodyDetails")->rowCount()==4);capture(&d,"free-body-point.png");
    });
    test("nodal load is explanatory and never duplicated as another applied arrow",[]{
        FreeBodyDialog d(Model::example("cantilever_h"));d.show();settle();auto*view=child<FreeBodyView>(&d,"freeBodyView");require(view->body()->loads.isEmpty()&&view->body()->nodeLoads.size()==1);for(const auto&glyph:view->glyphs())require(glyph.kind!="load");close(view->body()->ends.by.constantValue(),-10);auto*table=child<QTableWidget>(&d,"freeBodyDetails");require(table->item(2,0)->text().contains("节点载荷")&&table->item(2,6)->text().contains("不重复"));capture(&d,"free-body-nodal-load.png");
    });
    test("member selector and all-member table switch each isolated free body",[]{
        FreeBodyDialog d(Model::example("chain_numeric"),"M1");d.show();settle();auto*selector=child<QComboBox>(&d,"freeBodyMember");auto*view=child<FreeBodyView>(&d,"freeBodyView");require(selector->count()==2&&view->body()->loads[0].type=="uniform");selector->setCurrentIndex(selector->findData("M2"));settle();require(view->body()->memberId=="M2"&&view->body()->loads.size()==1&&view->body()->loads[0].type=="point");require(view->body()->ends.ma.isZero());capture(&d,"free-body-hinged-right.png");auto*tabs=child<QTabWidget>(&d,"freeBodyTabs");tabs->setCurrentIndex(2);settle();auto*all=child<QTableWidget>(&d,"freeBodyAllMembers");require(all->rowCount()==2);const auto point=all->visualItemRect(all->item(0,0)).center();QTest::mouseClick(all->viewport(),Qt::LeftButton,Qt::NoModifier,point);QTest::mouseDClick(all->viewport(),Qt::LeftButton,Qt::NoModifier,point);settle();require(selector->currentData()=="M1"&&tabs->currentIndex()==0);capture(&d,"free-body-hinged-left.png");
    });
    test("symbolic free body keeps geometry and actual signed end expressions",[]{
        FreeBodyDialog d(Model::example("chain_symbolic"),"M1");d.show();settle();auto*view=child<FreeBodyView>(&d,"freeBodyView");const auto&b=*view->body();require(b.distanceText(b.length)=="2*a"&&b.ends.mb.isZero());close(b.ends.ma.evaluate({{"F",10},{"q",2},{"a",2}}),36);require(child<QTableWidget>(&d,"freeBodyDetails")->item(0,5)->text().contains("a"));painted(view,true,true);const auto directory=qEnvironmentVariable("RODSTUDIO_TEST_PREVIEW_DIR");if(!directory.isEmpty())view->renderImage(1100).save(directory+"/free-body-full-symbolic.png");capture(&d,"free-body-symbolic.png");
    });
    test("vertical free body retains orientation and global force directions",[]{
        FreeBodyDialog d(Model::example("cantilever_v"));d.show();settle();auto*view=child<FreeBodyView>(&d,"freeBodyView");QPointF a,b;for(const auto&glyph:view->glyphs()){if(glyph.id=="A.Fx"){a=glyph.anchor;require(glyph.vector.x()<0);}if(glyph.id=="B.Fx"){b=glyph.anchor;require(glyph.vector.x()>0);}}require(a.y()>b.y());capture(&d,"free-body-vertical.png");
    });
    test("free-body precision updates labels without resolving or changing the model",[]{
        FormatGuard guard;auto m=Model::example("moment_point");m.loads[0].fy=-1./3;const auto before=m.toJson();FreeBodyDialog d(m);d.show();settle();auto*view=child<FreeBodyView>(&d,"freeBodyView");const double exact=view->body()->ends.ay.constantValue();dialogAction([&]{child<QPushButton>(&d,"freeBodyPrecision")->click();},[](QDialog*settings){child<QSpinBox>(settings,"decimalPlaces")->setValue(2);child<QCheckBox>(settings,"preferSimpleFractions")->setChecked(false);accept(settings);});require(child<QTableWidget>(&d,"freeBodyDetails")->item(0,4)->text()=="0.17 kN");require(view->body()->ends.ay.constantValue()==exact&&m.toJson()==before);require(child<QTableWidget>(&d,"freeBodyAllMembers")->rowCount()==1);
    });
    test("current free-body export button writes a complete independent PNG",[]{
        FreeBodyDialog d(Model::example("chain_symbolic"),"M2");d.show();settle();QTemporaryDir output;const auto path=output.filePath("M2.png");dialogAction([&]{child<QPushButton>(&d,"freeBodyExportCurrent")->click();},[&](QDialog*dialog){auto*f=qobject_cast<QFileDialog*>(dialog);require(f);f->selectFile(path);QMetaObject::invokeMethod(f,"accept",Qt::DirectConnection);});QImage image(path);require(!image.isNull()&&image.width()==2200&&image.height()>=1360);int ink=0;for(int y=image.height()-100;y<image.height()-12;++y)for(int x=20;x<image.width()-20;++x)if(qGray(image.pixel(x,y))<170)++ink;require(ink>100,"export legend clipped");require(child<QLabel>(&d,"freeBodyMessage")->text().contains("已导出"));
    });
    test("batch export creates one PNG per member and preserves previous exports",[]{
        FreeBodyDialog d(Model::example("chain_numeric"));d.show();settle();QTemporaryDir output;const auto first=d.saveAllPng(output.path());require(first.size()==2);for(const auto&path:first)require(!QImage(path).isNull());const auto second=d.saveAllPng(output.path());require(second.size()==2&&first[0]!=second[0]);require(QDir(output.path()).entryList({"*.png"},QDir::Files).size()==4);
    });
    test("unsupported component shows unknown actions while stable members stay solved",[]{
        auto m=Model::example("moment_point");m.addMember({10,0},{13,4});FreeBodyDialog d(m,"M2");d.show();settle();auto*view=child<FreeBodyView>(&d,"freeBodyView");require(d.diagrams().size()==2&&d.diagrams()[0].solved&&!d.diagrams()[1].solved);require(!view->body()->error.isEmpty());require(child<QTableWidget>(&d,"freeBodyAllMembers")->item(1,3)->text()=="待求示意");capture(&d,"free-body-pending.png");
    });
    test("numeric coordinate free body uses actual meter distances and keeps the source",[]{
        auto m=Model::example("length_point");m.setCoordinateOptions(true,"a",2);const auto saved=m.toJson();FreeBodyDialog d(m);d.show();settle();const auto&b=*child<FreeBodyView>(&d,"freeBodyView")->body();require(b.distanceText(b.length)=="8"&&b.coordinateCaption.contains("a=2"));require(b.ends.ay.text()=="F/2"&&m.toJson()==saved);capture(&d,"free-body-numeric-coordinates.png");
    });
    test("main toolbar and property button open each member free-body diagrams",[]{
        MainWindow w(true);w.show();settle();action(w,"铰接组合梁 · 2*a + 2*a");settle();const auto before=saved().toJson();auto*tree=child<QTreeWidget>(&w,"modelTree");tree->setCurrentItem(tree->findItems("M2",Qt::MatchExactly|Qt::MatchRecursive).first());settle();dialogAction([&]{child<QPushButton>(&w,"memberFreeBody")->click();},[](QDialog*d){require(dynamic_cast<FreeBodyDialog*>(d));require(child<QComboBox>(d,"freeBodyMember")->currentData()=="M2");d->reject();});dialogAction([&]{action(w,"受力分析图");},[](QDialog*d){require(dynamic_cast<FreeBodyDialog*>(d)->diagrams().size()==2);d->reject();});require(saved().toJson()==before);
    });
    test("hinge ring is selectable even when a node force overlaps its center",[]{
        auto m=Model::example("chain_numeric");Load l;l.type="point";l.nodeId="N2";m.addLoad(l);Canvas c(&m);c.resize(800,600);c.show();settle();c.fit();settle();const auto pixel=c.toScreen({2,0});require(c.hit(pixel).type=="load");require(c.hit(pixel+QPointF(8,0)).type=="hinge");c.selectionTarget="joints";QTest::mouseClick(&c,Qt::LeftButton,Qt::NoModifier,pixel.toPoint());require(c.selection.type=="hinge"&&c.selection.id=="N2");c.selectionTarget="loads";require(c.hit(pixel).type=="load");require(c.hit(pixel,false).type=="node");capture(&c,"hinge-ring-selection.png");
    });
    test("Backspace removes a selected point force and undo restores it",[]{
        MainWindow w(true);w.show();settle();action(w,"弯矩示例 · 简支梁集中力");settle();auto*c=child<Canvas>(&w,"modelCanvas");c->fit();QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,c->toScreen({3,0}).toPoint());settle();require(c->selection.type=="load");QTest::keyClick(c,Qt::Key_Backspace);settle();require(saved().loads.isEmpty()&&saved().members.size()==1);undo(w);require(saved().loads.size()==1);
    });
    test("Backspace removes a selected member and undo restores its geometry",[]{
        MainWindow w(true);w.show();settle();action(w,"简支梁");settle();auto*c=child<Canvas>(&w,"modelCanvas");c->fit();QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,c->toScreen({2,0}).toPoint());settle();require(c->selection.type=="member");QTest::keyClick(c,Qt::Key_Backspace);settle();require(saved().members.isEmpty()&&saved().nodes.isEmpty());undo(w);require(saved().members.size()==1&&saved().nodes.size()==2);
    });
    test("Backspace on a hinge preserves rods loads and can restore the hinge",[]{
        MainWindow w(true);w.show();settle();action(w,"铰接组合梁 · 数值");settle();auto*c=child<Canvas>(&w,"modelCanvas");c->fit();auto*mode=child<QComboBox>(&w,"selectionPriority");mode->setCurrentIndex(mode->findData("joints"));QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,c->toScreen({2,0}).toPoint());settle();require(c->selection.type=="hinge");require(child<QPushButton>(&w,"nodeFreeBody")->text().contains("铰链"));capture(&w,"hinge-properties.png");QTest::keyClick(c,Qt::Key_Backspace);settle();require(!saved().node("N2").hinge&&saved().members.size()==2&&saved().loads.size()==2);undo(w);require(saved().node("N2").hinge);
    });
    test("support graphic can be selected and deleted without deleting its rod",[]{
        MainWindow w(true);w.show();settle();action(w,"简支梁");settle();auto*c=child<Canvas>(&w,"modelCanvas");c->fit();settle();const auto pixel=c->toScreen({0,0})+QPointF(0,22);QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,pixel.toPoint());settle();require(c->selection.type=="support"&&c->selection.id=="N1");QTest::keyClick(c,Qt::Key_Backspace);settle();require(saved().node("N1").support.isEmpty()&&saved().members.size()==1);undo(w);require(saved().node("N1").support=="pin");
    });
    test("newly inserted hinge is selected as a removable connection",[]{
        MainWindow w(true);w.show();settle();action(w,"简支梁");settle();auto*c=child<Canvas>(&w,"modelCanvas");c->fit();button(&w,"插入内铰  J")->click();QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,c->toScreen({3,0}).toPoint());settle();require(c->selection.type=="hinge"&&saved().node("N3").hinge);QTest::keyClick(c,Qt::Key_Backspace);settle();require(saved().members.size()==2&&!saved().node("N3").hinge);undo(w);require(saved().node("N3").hinge);
    });
    test("Backspace works when the model tree has keyboard focus",[]{
        MainWindow w(true);w.show();settle();action(w,"弯矩示例 · 简支梁集中力");settle();auto*tree=child<QTreeWidget>(&w,"modelTree");tree->setCurrentItem(tree->findItems("P1",Qt::MatchExactly|Qt::MatchRecursive).first());settle();tree->setFocus();QTest::keyClick(tree,Qt::Key_Backspace);settle();require(saved().loads.isEmpty()&&saved().members.size()==1);
    });
    test("Backspace works from a property button without losing the selected object",[]{
        MainWindow w(true);w.show();settle();action(w,"简支梁");settle();auto*tree=child<QTreeWidget>(&w,"modelTree");tree->setCurrentItem(tree->findItems("M1",Qt::MatchExactly|Qt::MatchRecursive).first());settle();auto*b=child<QPushButton>(&w,"memberFreeBody");b->setFocus();QTest::keyClick(b,Qt::Key_Backspace);settle();require(saved().members.isEmpty());
    });
    test("Delete in a coordinate editor deletes text without deleting the member",[]{
        MainWindow w(true);w.show();settle();action(w,"简支梁");settle();auto*tree=child<QTreeWidget>(&w,"modelTree");tree->setCurrentItem(tree->findItems("M1",Qt::MatchExactly|Qt::MatchRecursive).first());settle();const auto before=saved().toJson();auto*field=child<NumberEdit>(&w,"memberBx");field->setFocus();field->setText("61");field->setCursorPosition(0);QTest::keyClick(field,Qt::Key_Delete);settle();require(field->text()=="1"&&saved().toJson()==before);
    });
    test("Delete in a modal load editor cannot remove the underlying load",[]{
        MainWindow w(true);w.show();settle();action(w,"弯矩示例 · 简支梁集中力");settle();auto*tree=child<QTreeWidget>(&w,"modelTree");tree->setCurrentItem(tree->findItems("P1",Qt::MatchExactly|Qt::MatchRecursive).first());settle();const auto before=saved().toJson();dialogAction([&]{button(&w,"编辑集中力")->click();},[](QDialog*d){auto*field=child<NumberEdit>(d,"loadFy");field->setFocus();field->selectAll();QTest::keyClick(field,Qt::Key_Delete);require(field->text().isEmpty());d->reject();});require(saved().toJson()==before);
    });
    test("Backspace works on the uniform-load bracket and couple graphic",[]{
        for(bool uniform:{true,false}){MainWindow w(true);w.show();settle();action(w,uniform?"弯矩示例 · 简支梁均布":"弯矩示例 · 集中力偶");settle();auto*c=child<Canvas>(&w,"modelCanvas");c->fit();settle();const auto pixel=uniform?c->toScreen({3,0})+QPointF(0,-46):c->momentMarks().first().center;QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,pixel.toPoint());settle();require(c->selection.type=="load"&&saved().load(c->selection.id).type==(uniform?"uniform":"moment"));QTest::keyClick(c,Qt::Key_Backspace);settle();require(saved().loads.isEmpty()&&saved().members.size()==1);}
    });
    test("Backspace during a load drag cancels the preview and cannot move a removed load",[]{
        MainWindow w(true);w.show();settle();action(w,"弯矩示例 · 简支梁集中力");settle();auto*c=child<Canvas>(&w,"modelCanvas");c->fit();const auto start=c->toScreen({3,0}),end=c->toScreen({4,0});QTest::mousePress(c,Qt::LeftButton,Qt::NoModifier,start.toPoint());QMouseEvent move(QEvent::MouseMove,end,c->mapToGlobal(end.toPoint()),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(c,&move);QTest::keyClick(c,Qt::Key_Backspace);QTest::mouseRelease(c,Qt::LeftButton,Qt::NoModifier,end.toPoint());settle();require(saved().loads.isEmpty()&&saved().members.size()==1);undo(w);require(saved().loads.size()==1);close(saved().position(saved().loads[0]).x(),3);
    });
    test("Backspace auto-repeat does not trigger repeated model deletions",[]{
        MainWindow w(true);w.show();settle();action(w,"简支梁");settle();auto*c=child<Canvas>(&w,"modelCanvas");c->fit();QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,c->toScreen({2,0}).toPoint());settle();QKeyEvent repeat(QEvent::KeyPress,Qt::Key_Backspace,Qt::NoModifier,QString(),true,2);QApplication::sendEvent(c,&repeat);require(saved().members.size()==1);QTest::keyClick(c,Qt::Key_Backspace);settle();require(saved().members.isEmpty());
    });
    test("deleting a plain node still removes its connected rods and nodal loads",[]{
        MainWindow w(true);w.show();settle();action(w,"水平悬臂梁");settle();auto*c=child<Canvas>(&w,"modelCanvas");c->fit();auto*target=child<QComboBox>(&w,"selectionPriority");target->setCurrentIndex(target->findData("geometry"));QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,c->toScreen({6,0}).toPoint());settle();require(c->selection.type=="node");QTest::keyClick(c,Qt::Key_Backspace);settle();require(saved().members.isEmpty()&&saved().loads.isEmpty());undo(w);require(saved().members.size()==1&&saved().loads.size()==1);
    });
    test("hinge double click and F9 open the selected joint free body",[]{
        MainWindow w(true);w.show();settle();action(w,"铰接组合梁 · 数值");settle();auto*c=child<Canvas>(&w,"modelCanvas");c->fit();auto*target=child<QComboBox>(&w,"selectionPriority");target->setCurrentIndex(target->findData("joints"));const auto pixel=c->toScreen({2,0}).toPoint();dialogAction([&]{QTest::mouseDClick(c,Qt::LeftButton,Qt::NoModifier,pixel);},[](QDialog*d){require(dynamic_cast<JointFreeBodyDialog*>(d));require(child<QComboBox>(d,"jointFreeBodyNode")->currentData()=="N2");d->reject();});c->setFocus();w.activateWindow();settle();dialogAction([&]{QTest::keyClick(c,Qt::Key_F9);},[](QDialog*d){require(dynamic_cast<JointFreeBodyDialog*>(d));require(child<QComboBox>(d,"jointFreeBodyNode")->currentData()=="N2");d->reject();});
    });
    test("hinge node property button and the F10 menu expose joint analysis",[]{
        MainWindow w(true);w.show();settle();action(w,"铰接组合梁 · 数值");settle();auto*tree=child<QTreeWidget>(&w,"modelTree");tree->setCurrentItem(tree->findItems("内铰 N2",Qt::MatchExactly|Qt::MatchRecursive).first());settle();dialogAction([&]{child<QPushButton>(&w,"nodeFreeBody")->click();},[](QDialog*d){require(child<QComboBox>(d,"jointFreeBodyNode")->currentData()=="N2");d->reject();});auto*c=child<Canvas>(&w,"modelCanvas");w.activateWindow();c->setFocus();settle();dialogAction([&]{QTest::keyClick(c,Qt::Key_F10);},[](QDialog*d){require(dynamic_cast<JointFreeBodyDialog*>(d)->diagrams().size()==3);d->reject();});
    });
    test("joint view paints opposite member forces and keeps hinge couples zero",[]{
        JointFreeBodyDialog d(Model::example("chain_numeric"),"N2");d.show();settle();auto*view=child<JointFreeBodyView>(&d,"jointFreeBodyView");require(view->body()->equilibrium&&view->body()->node.hinge);require(view->glyphs().size()==2);require(view->glyphs()[0].vector.y()<0&&view->glyphs()[1].vector.y()>0);require(child<QTableWidget>(&d,"jointDetails")->rowCount()==3);capture(&d,"joint-hinge.png");const auto dir=qEnvironmentVariable("RODSTUDIO_TEST_PREVIEW_DIR");if(!dir.isEmpty())view->renderImage(1100).save(dir+"/joint-hinge-full.png");
    });
    test("joint node selector and all-node double click switch to the support",[]{
        JointFreeBodyDialog d(Model::example("chain_numeric"),"N2");d.show();settle();auto*selector=child<QComboBox>(&d,"jointFreeBodyNode");require(selector->count()==3);selector->setCurrentIndex(selector->findData("N3"));settle();require(child<JointFreeBodyView>(&d,"jointFreeBodyView")->body()->node.support=="roller");auto*tabs=child<QTabWidget>(&d,"jointTabs");tabs->setCurrentIndex(2);settle();auto*all=child<QTableWidget>(&d,"jointAllNodes");const auto point=all->visualItemRect(all->item(0,0)).center();QTest::mouseClick(all->viewport(),Qt::LeftButton,Qt::NoModifier,point);QTest::mouseDClick(all->viewport(),Qt::LeftButton,Qt::NoModifier,point);settle();require(selector->currentData()=="N1"&&tabs->currentIndex()==0);close(child<JointFreeBodyView>(&d,"jointFreeBodyView")->body()->rm.constantValue(),14);capture(&d,"joint-fixed-support.png");
    });
    test("symbolic joint diagram keeps member expressions and symbolic position",[]{
        auto m=Model::example("chain_symbolic");const auto before=m.toJson();JointFreeBodyDialog d(m,"N2");d.show();settle();auto*view=child<JointFreeBodyView>(&d,"jointFreeBodyView");require(view->body()->coordinateText(view->body()->node.p.x())=="2*a");require(child<QTableWidget>(&d,"jointDetails")->item(0,3)->text()=="F/2");require(m.toJson()==before);capture(&d,"joint-symbolic.png");
    });
    test("joint precision refreshes only display and keeps exact results",[]{
        FormatGuard guard;auto m=Model::example("moment_point");m.loads[0].fy=-1./3;const auto before=m.toJson();JointFreeBodyDialog d(m,"N1");d.show();settle();const double exact=child<JointFreeBodyView>(&d,"jointFreeBodyView")->body()->ry.constantValue();dialogAction([&]{child<QPushButton>(&d,"jointPrecision")->click();},[](QDialog*settings){child<QSpinBox>(settings,"decimalPlaces")->setValue(2);child<QCheckBox>(settings,"preferSimpleFractions")->setChecked(false);accept(settings);});require(child<QTableWidget>(&d,"jointDetails")->item(0,3)->text()=="-0.17");require(child<JointFreeBodyView>(&d,"jointFreeBodyView")->body()->ry.constantValue()==exact&&m.toJson()==before);
    });
    test("joint export button saves a full-height PNG with its bottom legend",[]{
        JointFreeBodyDialog d(Model::example("chain_symbolic"),"N1");d.show();settle();QTemporaryDir output;const auto path=output.filePath("N1.png");dialogAction([&]{child<QPushButton>(&d,"jointExportCurrent")->click();},[&](QDialog*dialog){auto*f=qobject_cast<QFileDialog*>(dialog);require(f);f->selectFile(path);QMetaObject::invokeMethod(f,"accept",Qt::DirectConnection);});QImage image(path);require(!image.isNull()&&image.width()==2200&&image.height()>=1400);int ink=0;for(int y=image.height()-95;y<image.height()-12;++y)for(int x=20;x<image.width()-20;++x)if(qGray(image.pixel(x,y))<170)++ink;require(ink>100,"joint legend clipped");
    });
    test("batch joint export writes each node and preserves prior images",[]{
        JointFreeBodyDialog d(Model::example("chain_numeric"));d.show();settle();QTemporaryDir output;require(d.saveAllPng(output.path()).size()==3);require(d.saveAllPng(output.path()).size()==3);require(QDir(output.path()).entryList({"*.png"},QDir::Files).size()==6);
    });
    test("triangle template dialog adds three rods with editable numeric dimensions",[]{
        MainWindow w(true);w.show();settle();action(w,"简支梁");settle();dialogAction([&]{action(w,"三杆三角形");},[](QDialog*d){type(child<NumberEdit>(d,"templateOriginX"),"10");type(child<NumberEdit>(d,"templateOriginY"),"1");type(child<NumberEdit>(d,"templateWidth"),"6");type(child<NumberEdit>(d,"templateHeight"),"4");capture(d,"template-triangle-dialog.png");accept(d);});const auto m=saved();require(m.members.size()==4&&m.nodes.size()==5&&m.node("N3").hinge&&m.node("N3").support=="pin");close(m.length("M3"),5);require(m.node("N3").p==QPointF(10,1));capture(&w,"template-triangle-model.png");undo(w);require(saved().members.size()==1);action(w,"重做");settle();require(saved().members.size()==4);
    });
    test("square template dialog creates four equal rods without forced supports",[]{
        MainWindow w(true);w.show();settle();action(w,"简支梁");settle();dialogAction([&]{action(w,"四杆正方形");},[](QDialog*d){type(child<NumberEdit>(d,"templateOriginX"),"10");type(child<NumberEdit>(d,"templateOriginY"),"-1");type(child<NumberEdit>(d,"templateWidth"),"3");child<QCheckBox>(d,"templateSupports")->setChecked(false);require(child<QComboBox>(d,"templateConnection")->currentData()=="rigid");capture(d,"template-square-dialog.png");accept(d);});const auto m=saved();require(m.members.size()==5&&m.nodes.size()==6);for(int i=2;i<=5;++i)close(m.length("M"+QString::number(i)),3);require(m.node("N3").support.isEmpty()&&!m.node("N3").hinge);capture(&w,"template-square-model.png");
    });
    test("symbolic template dimensions use the current length parameter",[]{
        MainWindow w(true);w.show();settle();action(w,"符号杆长 · 4*a 集中力");settle();dialogAction([&]{action(w,"三杆三角形");},[](QDialog*d){type(child<NumberEdit>(d,"templateOriginX"),"6*a");type(child<NumberEdit>(d,"templateOriginY"),"0");type(child<NumberEdit>(d,"templateWidth"),"4*a");type(child<NumberEdit>(d,"templateHeight"),"3*a");accept(d);});const auto m=saved();require(m.lengthParameter=="a"&&m.symbolicCoordinates());close(m.node("N3").p.x(),6);require(m.distanceText(m.length("M2"))=="4*a");
    });
    test("numeric-reference templates interpret dimensions in actual meters",[]{
        MainWindow w(true);w.show();settle();action(w,"符号杆长 · 4*a 集中力");settle();coordinates(w,true,"a",2);dialogAction([&]{action(w,"四杆正方形");},[](QDialog*d){type(child<NumberEdit>(d,"templateOriginX"),"12");type(child<NumberEdit>(d,"templateOriginY"),"0");type(child<NumberEdit>(d,"templateWidth"),"8");accept(d);});const auto m=saved();require(m.numericCoordinates&&m.lengthReference==2);close(m.node("N3").p.x(),6);close(m.length("M2"),4);require(m.distanceText(m.length("M2"))=="8");
    });
    test("overlapping template reports an inline error and cancel preserves source",[]{
        MainWindow w(true);w.show();settle();action(w,"简支梁");settle();const auto before=saved().toJson();dialogAction([&]{action(w,"三杆三角形");},[](QDialog*d){child<QCheckBox>(d,"templateMerge")->setChecked(false);type(child<NumberEdit>(d,"templateOriginX"),"0");type(child<NumberEdit>(d,"templateOriginY"),"0");accept(d);require(d->isVisible()&&!child<QLabel>(d,"templateError")->text().isEmpty());d->reject();});require(saved().toJson()==before);
    });
    test("triangular hinge diagram solves alongside the existing beam",[]{
        auto m=Model::example("moment_point");m.addStructure("triangle",{10,0},6,4,true,true);JointFreeBodyDialog d(m,"N3");d.show();settle();auto*view=child<JointFreeBodyView>(&d,"jointFreeBodyView");require(view->body()->solved&&view->body()->equilibrium&&child<QLabel>(&d,"jointMessage")->text().isEmpty());require(child<QTableWidget>(&d,"jointAllNodes")->item(0,3)->text()=="已求解");for(const auto&a:view->body()->members)require(a.mz.isZero());capture(&d,"joint-triangle-solved.png");
    });
    test("three-member hinge has enabled editing and shows each branch force",[]{
        MainWindow w(true);w.show();settle();action(w,"多杆内铰 · 三杆数值");settle();auto*tree=child<QTreeWidget>(&w,"modelTree");tree->setCurrentItem(tree->findItems("N2",Qt::MatchExactly|Qt::MatchRecursive).first());settle();require(button(&w,"内铰 · 改为刚接")->isEnabled());button(&w,"内铰 · 改为刚接")->click();settle();require(!saved().node("N2").hinge);button(&w,"刚接 · 改为内铰")->click();settle();require(saved().degree("N2")==3&&saved().node("N2").hinge);dialogAction([&]{child<QPushButton>(&w,"nodeFreeBody")->click();},[](QDialog*d){const auto&b=*child<JointFreeBodyView>(d,"jointFreeBodyView")->body();require(b.members.size()==3&&b.solved&&b.equilibrium);for(const auto&member:b.members)require(member.mz.isZero());capture(d,"multi-hinge-node.png");d->reject();});capture(&w,"multi-hinge-properties.png");
    });
    test("coordinate modeling can add a fourth rod to an existing hinge",[]{
        MainWindow w(true);w.show();settle();action(w,"多杆内铰 · 三杆数值");settle();dialogAction([&]{child<QPushButton>(&w,"preciseMember")->click();},[](QDialog*d){type(child<NumberEdit>(d,"newMemberAx"),"0");type(child<NumberEdit>(d,"newMemberAy"),"0");type(child<NumberEdit>(d,"newMemberBx"),"0");type(child<NumberEdit>(d,"newMemberBy"),"-2");accept(d);});require(saved().degree("N2")==4&&saved().node("N2").hinge&&saved().members.size()==4);undo(w);require(saved().degree("N2")==3&&saved().node("N2").hinge);
    });
    test("multi-member hinge saves and reopens through the real version-seven file path",[]{
        MainWindow w(true);w.show();settle();action(w,"多杆内铰 · 三杆符号");settle();const auto before=saved().toJson();QTemporaryDir directory;const auto path=directory.filePath("multi.json");dialogAction([&]{action(w,"保存");},[&](QDialog*d){auto*f=qobject_cast<QFileDialog*>(d);require(f);f->selectFile(path);QMetaObject::invokeMethod(f,"accept",Qt::DirectConnection);});QFile f(path);require(f.open(QIODevice::ReadOnly));require(QJsonDocument::fromJson(f.readAll()).object()["version"].toInt()==7);MainWindow reopened(true);reopened.show();settle();dialogAction([&]{action(reopened,"打开 JSON");},[&](QDialog*d){auto*f=qobject_cast<QFileDialog*>(d);require(f);f->selectFile(path);QMetaObject::invokeMethod(f,"accept",Qt::DirectConnection);});require(saved().toJson()==before&&saved().node("N2").hinge&&saved().degree("N2")==3);
    });
    test("dragging a blank area box-selects a complete structure and opens group controls",[]{
        MainWindow w(true);w.show();settle();action(w,"铰接组合梁 · 数值");settle();auto*c=child<Canvas>(&w,"modelCanvas");c->fit();settle();boxAll(*c);require(c->selectedItems().size()==7);require(child<QPushButton>(&w,"groupMove")->isVisible()&&child<QPushButton>(&w,"groupDuplicate")->isVisible());require(child<QLabel>(&w,"selectionSummary")->text().contains("2 根杆件"));capture(&w,"box-selection-group.png");
    });
    test("box selection works in either direction and respects the selection filter",[]{
        auto m=Model::example("chain_numeric");Canvas c(&m);c.resize(900,650);c.show();settle();c.fit();settle();const QRectF box(QPointF(4,42),QPointF(c.width()-4,c.height()-42));const auto all=c.boxSelection(box);screenDrag(c,box.bottomRight(),box.topLeft());require(c.selectedItems().size()==all.size()&&all.size()==7);c.selectionTarget="loads";boxAll(c);require(c.selectedItems().size()==2);for(const auto&s:c.selectedItems())require(s.type=="load");c.selectionTarget="joints";boxAll(c);require(c.selectedItems().size()==3);for(const auto&s:c.selectedItems())require(s.isNode());
    });
    test("Shift click accumulates and removes objects without moving geometry",[]{
        MainWindow w(true);w.show();settle();action(w,"铰接组合梁 · 数值");settle();auto*c=child<Canvas>(&w,"modelCanvas");c->fit();c->selectionTarget="geometry";const auto before=saved().toJson();QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,c->toScreen({.5,0}).toPoint());QTest::mouseClick(c,Qt::LeftButton,Qt::ShiftModifier,c->toScreen({3.5,0}).toPoint());settle();require(c->selectedItems().size()==2);QTest::mouseClick(c,Qt::LeftButton,Qt::ShiftModifier,c->toScreen({.5,0}).toPoint());settle();require(c->selectedItems().size()==1&&c->selection.id=="M2");require(saved().toJson()==before);
    });
    test("dragging a box-selected group translates shared nodes and loads once",[]{
        MainWindow w(true);w.show();settle();action(w,"铰接组合梁 · 数值");settle();auto*c=child<Canvas>(&w,"modelCanvas");c->fit();c->snap=false;settle();boxAll(*c);const auto before=saved();const auto delta=c->toWorld(c->toScreen({2.25,1}).toPoint())-c->toWorld(c->toScreen({1,0}).toPoint());drag(*c,{1,0},{2.25,1});const auto after=saved();for(const auto&n:before.nodes){close(after.node(n.id).p.x(),n.p.x()+delta.x());close(after.node(n.id).p.y(),n.p.y()+delta.y());}for(const auto&l:before.loads){close(after.position(after.load(l.id)).x(),before.position(l).x()+delta.x());close(after.position(after.load(l.id)).y(),before.position(l).y()+delta.y());}require(after.node("N2").hinge&&c->selectedItems().size()==7);close(after.length("M1"),2);undo(w);require(saved().toJson()==before.toJson());action(w,"重做");settle();require(saved().toJson()==after.toJson());capture(&w,"group-dragged.png");
    });
    test("the group move dialog uses exact numerical displacement and preserves force input",[]{
        MainWindow w(true);w.show();settle();action(w,"多杆内铰 · 三杆数值");settle();auto*c=child<Canvas>(&w,"modelCanvas");c->fit();settle();boxAll(*c);dialogAction([&]{child<QPushButton>(&w,"groupMove")->click();},[](QDialog*d){type(child<NumberEdit>(d,"groupDeltaX"),"2.5");type(child<NumberEdit>(d,"groupDeltaY"),"1");capture(d,"group-move-dialog.png");accept(d);});require(saved().node("N2").p==QPointF(2.5,1)&&saved().node("N2").hinge);require(saved().loads.size()==4);close(saved().load("P1").fy,-8);undo(w);require(saved().node("N2").p==QPointF(0,0));
    });
    test("copying a selected structure keeps supports hinge and all attached loads",[]{
        MainWindow w(true);w.show();settle();action(w,"铰接组合梁 · 2*a + 2*a");settle();auto*c=child<Canvas>(&w,"modelCanvas");c->fit();settle();boxAll(*c);dialogAction([&]{child<QPushButton>(&w,"groupDuplicate")->click();},[](QDialog*d){type(child<NumberEdit>(d,"groupDeltaX"),"6*a");type(child<NumberEdit>(d,"groupDeltaY"),"2*a");accept(d);});const auto m=saved();require(m.nodes.size()==6&&m.members.size()==4&&m.loads.size()==4&&m.node("N5").hinge);require(m.node("N4").support=="fixed"&&m.node("N6").support=="roller");require(m.loads[2].componentText("fy")=="-F"&&m.loads[3].componentText("qy")=="-q");capture(&w,"group-copied-symbolic.png");undo(w);require(saved().members.size()==2);action(w,"重做");settle();require(saved().members.size()==4);
    });
    test("Ctrl+A Ctrl+C and Ctrl+V paste an immutable multi-hinge snapshot",[]{
        MainWindow w(true);w.show();settle();action(w,"多杆内铰 · 三杆数值");settle();auto*c=child<Canvas>(&w,"modelCanvas");w.activateWindow();c->setFocus();QTest::keyClick(c,Qt::Key_A,Qt::ControlModifier);settle();require(c->selectedItems().size()==11);QTest::keyClick(c,Qt::Key_C,Qt::ControlModifier);dialogAction([&]{QTest::keyClick(c,Qt::Key_V,Qt::ControlModifier);},[](QDialog*d){require(d->objectName()=="groupTransform");type(child<NumberEdit>(d,"groupDeltaX"),"12");type(child<NumberEdit>(d,"groupDeltaY"),"0");accept(d);});require(saved().members.size()==6&&saved().nodes.size()==8&&saved().loads.size()==8&&saved().degree("N6")==3&&saved().node("N6").hinge);require(saved().node("N6").p==QPointF(12,0));
    });
    test("Ctrl+D opens duplicate displacement for one selected member",[]{
        MainWindow w(true);w.show();settle();action(w,"简支梁");settle();auto*c=child<Canvas>(&w,"modelCanvas");c->fit();QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,c->toScreen({2,0}).toPoint());dialogAction([&]{QTest::keyClick(c,Qt::Key_D,Qt::ControlModifier);},[](QDialog*d){type(child<NumberEdit>(d,"groupDeltaX"),"8");accept(d);});require(saved().members.size()==2&&saved().nodes.size()==4&&saved().node("N3").support=="pin");
    });
    test("text editors retain Ctrl+A Ctrl+C and Ctrl+V behavior",[]{
        MainWindow w(true);w.show();settle();action(w,"简支梁");settle();auto*tree=child<QTreeWidget>(&w,"modelTree");tree->setCurrentItem(tree->findItems("M1",Qt::MatchExactly|Qt::MatchRecursive).first());settle();auto*field=child<NumberEdit>(&w,"memberBx");field->setFocus();QTest::keyClick(field,Qt::Key_A,Qt::ControlModifier);QTest::keyClick(field,Qt::Key_C,Qt::ControlModifier);require(QApplication::clipboard()->text()=="6");QApplication::clipboard()->setText("7.25");QTest::keyClick(field,Qt::Key_V,Qt::ControlModifier);require(field->text()=="7.25");require(child<Canvas>(&w,"modelCanvas")->selectedItems().size()==1);close(saved().length("M1"),6);
    });
    test("group Backspace removes every selected object as one undoable operation",[]{
        MainWindow w(true);w.show();settle();action(w,"多杆内铰 · 三杆数值");settle();auto*c=child<Canvas>(&w,"modelCanvas");c->fit();settle();boxAll(*c);const auto before=saved().toJson();QTest::keyClick(c,Qt::Key_Backspace);settle();require(saved().members.isEmpty()&&saved().nodes.isEmpty()&&saved().loads.isEmpty());undo(w);require(saved().toJson()==before);
    });
    test("Escape cancels marquee and group previews without changing model data",[]{
        MainWindow w(true);w.show();settle();action(w,"铰接组合梁 · 数值");settle();auto*c=child<Canvas>(&w,"modelCanvas");c->fit();settle();boxAll(*c);const auto before=saved().toJson();const auto start=c->toScreen({1,0}),end=c->toScreen({2,1});QTest::mousePress(c,Qt::LeftButton,Qt::NoModifier,start.toPoint());QMouseEvent move(QEvent::MouseMove,end,c->mapToGlobal(end.toPoint()),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(c,&move);QTest::keyClick(c,Qt::Key_Escape);QTest::mouseRelease(c,Qt::LeftButton,Qt::NoModifier,end.toPoint());settle();require(saved().toJson()==before&&c->selectedItems().size()==7);QTest::mousePress(c,Qt::LeftButton,Qt::NoModifier,QPoint(4,42));QTest::keyClick(c,Qt::Key_Escape);QTest::mouseRelease(c,Qt::LeftButton,Qt::NoModifier,QPoint(c->width()-4,c->height()-42));settle();require(c->selectedItems().size()==7&&saved().toJson()==before);
    });
    test("invalid group copy reports an inline error and leaves data and undo state untouched",[]{
        MainWindow w(true);w.show();settle();action(w,"铰接组合梁 · 数值");settle();auto*c=child<Canvas>(&w,"modelCanvas");c->fit();settle();boxAll(*c);const auto before=saved().toJson();dialogAction([&]{child<QPushButton>(&w,"groupDuplicate")->click();},[](QDialog*d){type(child<NumberEdit>(d,"groupDeltaX"),"0");type(child<NumberEdit>(d,"groupDeltaY"),"0");accept(d);require(d->isVisible()&&!child<QLabel>(d,"groupTransformError")->text().isEmpty());d->reject();});require(saved().toJson()==before&&c->selectedItems().size()==7);
    });
    test("numeric-reference group displacement is entered in actual meters",[]{
        MainWindow w(true);w.show();settle();action(w,"铰接组合梁 · 2*a + 2*a");settle();coordinates(w,true,"a",2);auto*c=child<Canvas>(&w,"modelCanvas");c->fit();settle();boxAll(*c);dialogAction([&]{child<QPushButton>(&w,"groupMove")->click();},[](QDialog*d){type(child<NumberEdit>(d,"groupDeltaX"),"4");type(child<NumberEdit>(d,"groupDeltaY"),"0");accept(d);});close(saved().node("N1").p.x(),2);require(saved().distanceText(saved().node("N1").p.x())=="4"&&saved().numericCoordinates);
    });
    test("dense load node member and dimension labels avoid each other without changing geometry",[]{
        auto m=denseLabels();const auto before=m.toJson();Canvas c(&m);c.resize(1200,850);c.show();settle();c.fit();settle();const auto marks=c.labelMarks();require(marks.size()>=16);for(int i=0;i<marks.size();++i){require(QRectF(0,0,c.width(),c.height()).contains(marks[i].bounds));for(int j=0;j<i;++j)require(!marks[i].bounds.intersects(marks[j].bounds),"automatic labels still overlap");}bool leader=false;for(const auto&mark:marks)leader=leader||mark.leader;require(leader&&m.toJson()==before);capture(&c,"automatic-labels-dense.png");c.automaticLabels=false;c.update();settle();int overlaps=0;const auto raw=c.labelMarks();for(int i=0;i<raw.size();++i)for(int j=0;j<i;++j)overlaps+=raw[i].bounds.intersects(raw[j].bounds);require(overlaps>0&&m.toJson()==before);capture(&c,"labels-without-avoidance.png");
    });
    test("displaced load labels remain selectable and drag the real application point",[]{
        auto m=denseLabels();Canvas c(&m);c.resize(1200,850);c.snap=false;c.show();settle();c.fit();settle();LabelMark chosen;bool found=false;for(const auto&mark:c.labelMarks())if(mark.kind=="load"&&mark.id=="P1"){chosen=mark;found=true;break;}require(found&&c.hit(chosen.bounds.center()).id=="P1","displaced label hit region missing");const auto expression=m.load("P1").componentText("fy");const double old=m.position(m.load("P1")).x();const double dx=(c.toWorld(chosen.bounds.center()+QPointF(40,0))-c.toWorld(chosen.bounds.center())).x();c.onMoveLoad=[&](QString id,QString member,double t){m.moveLoad(id,member,t);};screenDrag(c,chosen.bounds.center(),chosen.bounds.center()+QPointF(40,0));close(m.position(m.load("P1")).x(),old+dx);require(m.load("P1").componentText("fy")==expression,"moving changed the load expression");
    });
    test("automatic label placement recomputes after resize and zoom with live hit regions",[]{
        auto m=denseLabels();Canvas c(&m);c.resize(1000,750);c.show();settle();c.fit();settle();const auto before=m.toJson();c.resize(1250,850);c.zoom(1.1);settle();for(const auto&mark:c.labelMarks()){require(QRectF(0,0,c.width(),c.height()).contains(mark.bounds));if(mark.kind=="load")require(c.hit(mark.bounds.center()).id==mark.id);}require(m.toJson()==before);
    });
    test("the view toggle disables label avoidance without mutating saved data",[]{
        MainWindow w(true);w.show();settle();action(w,"多杆内铰 · 三杆数值");settle();const auto before=saved().toJson();auto*c=child<Canvas>(&w,"modelCanvas");QAction*toggle=nullptr;for(auto*a:w.findChildren<QAction*>())if(a->objectName()=="automaticLabels")toggle=a;require(toggle&&toggle->isChecked()&&c->automaticLabels);toggle->trigger();settle();require(!c->automaticLabels&&saved().toJson()==before);toggle->trigger();settle();require(c->automaticLabels&&saved().toJson()==before);capture(&w,"multi-hinge-automatic-labels.png");
    });
    test("hiding labels clears text hitboxes while keeping actual load graphics selectable",[]{
        auto m=denseLabels();Canvas c(&m);c.resize(1100,800);c.show();settle();c.fit();settle();c.labels=false;c.update();settle();require(c.labelMarks().isEmpty()&&c.dimensionMarks().isEmpty());const auto point=c.toScreen(m.position(m.load("P1")));require(c.hit(point).type=="load");
    });
    test("fresh preferences use compact annotations and migrate old fraction defaults to decimals",[]{
        AppViewGuard guard;{QSettings settings;settings.beginGroup("canvasDisplay");settings.remove("");}QSettings().setValue("display/decimalDefaultV0160",false);DisplayFormat::setOptions(6,true);MainWindow w(true);w.show();settle();action(w,"弯矩示例 · 简支梁集中力");settle();auto*c=child<Canvas>(&w,"modelCanvas");c->fit();settle();require(c->display.presetKey()=="compact"&&!DisplayFormat::preferFractions());require(marks(*c,"node")==0&&marks(*c,"dimension")==0&&marks(*c,"member")==1&&marks(*c,"load")==1);for(const auto&mark:c->labelMarks()){require(!mark.leader);if(mark.kind=="member")require(mark.text=="M1");}capture(&w,"compact-default.png");
    });
    test("quantity dialog independently filters IDs lengths load values dimensions and leaders",[]{
        AppViewGuard guard;MainWindow w(true);w.show();settle();action(w,"符号示例 · 混合荷载");settle();const auto before=saved().toJson();dialogAction([&]{child<QPushButton>(&w,"canvasDisplaySettings")->click();},[](QDialog*d){for(const auto*key:{"memberIds","memberLengths","nodeIds","hingeText","segmentLengths","totalLengths","leaders","pointValues","momentValues"})child<QCheckBox>(d,qPrintable("display_"+QString::fromLatin1(key)))->setChecked(false);child<QCheckBox>(d,"display_uniformValues")->setChecked(true);capture(d,"quantity-checkboxes.png");accept(d);});auto*c=child<Canvas>(&w,"modelCanvas");require(marks(*c,"member")==0&&marks(*c,"node")==0&&marks(*c,"dimension")==0&&marks(*c,"load")==3);for(const auto&mark:c->labelMarks()){require(!mark.leader);if(mark.id.startsWith("P")||mark.id.startsWith("C"))require(mark.text==mark.id);if(mark.id.startsWith("Q"))require(mark.text.contains("kN/m"));}require(saved().toJson()==before&&child<QComboBox>(&w,"canvasDisplayPreset")->currentData()=="custom");capture(&w,"quantity-values-filtered.png");
    });
    test("hidden load types lose their graphics and hit regions but remain in all calculations",[]{
        AppViewGuard guard;MainWindow w(true);w.show();settle();action(w,"符号示例 · 混合荷载");settle();const auto before=saved();dialogAction([&]{child<QPushButton>(&w,"canvasDisplaySettings")->click();},[](QDialog*d){child<QCheckBox>(d,"display_uniformLoads")->setChecked(false);child<QCheckBox>(d,"display_moments")->setChecked(false);require(!child<QCheckBox>(d,"display_uniformValues")->isEnabled());accept(d);});auto*c=child<Canvas>(&w,"modelCanvas");require(c->momentMarks().isEmpty());for(const auto&mark:c->labelMarks())if(mark.kind=="load")require(mark.id.startsWith("P"));for(const auto&l:before.loads)if(l.type!="point")for(const auto&h:c->hits(c->toScreen(before.position(l))))require(h.type!="load"||h.id!=l.id);require(saved().toJson()==before.toJson()&&FreeBodySolver::calculate(saved())[0].loads.size()==3);c->selectAll();int loads=0;for(const auto&s:c->selectedItems())loads+=s.type=="load";require(loads==3);capture(&w,"hidden-load-types.png");
    });
    test("selected-only annotations follow the current selection and include related dimensions",[]{
        AppViewGuard guard;MainWindow w(true);w.show();settle();action(w,"符号示例 · 混合荷载");settle();preset(w,"selected");auto*c=child<Canvas>(&w,"modelCanvas");require(c->labelMarks().isEmpty());auto*tree=child<QTreeWidget>(&w,"modelTree");tree->setCurrentItem(tree->findItems("P1",Qt::MatchExactly|Qt::MatchRecursive).first());settle();require(marks(*c,"load")==1&&marks(*c,"dimension")>0);for(const auto&mark:c->labelMarks())if(mark.kind=="load")require(mark.id=="P1");capture(&w,"selected-only-annotations.png");
    });
    test("dimension preset and total-only selection draw the requested lengths",[]{
        AppViewGuard guard;MainWindow w(true);w.show();settle();action(w,"符号杆长 · 4*a 集中力");settle();preset(w,"dimensions");auto*c=child<Canvas>(&w,"modelCanvas");require(marks(*c,"load")==0&&marks(*c,"member")==0&&marks(*c,"node")==2&&c->dimensionMarks().size()==3);dialogAction([&]{child<QPushButton>(&w,"canvasDisplaySettings")->click();},[](QDialog*d){child<QCheckBox>(d,"display_segmentLengths")->setChecked(false);child<QCheckBox>(d,"display_totalLengths")->setChecked(true);accept(d);});require(c->dimensionMarks().size()==1&&c->dimensionMarks()[0].total&&c->dimensionMarks()[0].text=="总长 4*a");
    });
    test("view preferences persist across windows and cancellation keeps the old view",[]{
        AppViewGuard guard;MainWindow w(true);w.show();settle();action(w,"简支梁");settle();preset(w,"loads");const auto before=saved().toJson();dialogAction([&]{child<QPushButton>(&w,"canvasDisplaySettings")->click();},[](QDialog*d){child<QCheckBox>(d,"display_nodeIds")->setChecked(true);d->reject();});require(child<Canvas>(&w,"modelCanvas")->display.presetKey()=="loads");MainWindow second(true);second.show();settle();require(child<Canvas>(&second,"modelCanvas")->display.presetKey()=="loads");require(saved().toJson()==before);
    });
    test("dense structure presets reduce annotations without editing the underlying model",[]{
        auto m=denseLabels();m.addStructure("square",{10,0},4,4,false,false);m.addStructure("triangle",{-10,0},6,4,true,true);Canvas c(&m);c.resize(1250,850);c.show();settle();c.fit();settle();const auto before=m.toJson();const int all=c.labelMarks().size();capture(&c,"busy-all-quantities.png");c.display=CanvasDisplayOptions::preset("compact");c.update();settle();require(c.labelMarks().size()<all&&marks(c,"node")==0&&marks(c,"dimension")==0);for(const auto&mark:c.labelMarks())require(!mark.leader);capture(&c,"busy-compact-quantities.png");c.display=CanvasDisplayOptions::preset("selected");c.update();settle();require(c.labelMarks().isEmpty()&&m.toJson()==before);
    });
    test("left palette buttons arm triangle and square placement tools",[]{
        MainWindow w(true);w.show();settle();auto*triangle=child<TemplateButton>(&w,"palette_triangle");auto*square=child<TemplateButton>(&w,"palette_square");require(triangle->parentWidget()!=w.menuBar());triangle->click();require(child<Canvas>(&w,"modelCanvas")->tool=="template_triangle");square->click();require(child<Canvas>(&w,"modelCanvas")->tool=="template_square");capture(&w,"left-template-palette.png");
    });
    test("drawing a triangle template on the canvas creates a whole selected structure and one undo step",[]{
        MainWindow w(true);w.show();settle();action(w,"简支梁");settle();auto*c=child<Canvas>(&w,"modelCanvas");c->fit();settle();const auto before=saved().toJson();child<TemplateButton>(&w,"palette_triangle")->click();screenDrag(*c,c->toScreen({1,1.5}),c->toScreen({4,3.5}));require(saved().members.size()==4&&saved().nodes.size()==5&&saved().node("N3").hinge);close(saved().length("M2"),3);require(saved().node("N3").p==QPointF(1,1.5)&&c->tool=="select"&&c->selectedItems().size()==3);capture(&w,"triangle-drawn-from-palette.png");undo(w);require(saved().toJson()==before);
    });
    test("square drag uses equal sides and keeps all corners on the visible grid",[]{
        Model m;Canvas c(&m);c.resize(900,650);c.show();settle();c.fit();c.setTool("template_square");c.onTemplate=[&](const TemplatePlacement&p){m.addStructure(p.type,p.origin,p.width,p.height,false,true,p.inverted);return true;};screenDrag(c,c.toScreen({0,0}),c.toScreen({2,1.5}),Qt::ShiftModifier);require(m.members.size()==4);for(const auto&bar:m.members)close(m.length(bar.id),2);for(const auto&n:m.nodes){close(n.p.x()/c.gridStep(),std::round(n.p.x()/c.gridStep()));close(n.p.y()/c.gridStep(),std::round(n.p.y()/c.gridStep()));}
    });
    test("template drag shows a live preview and Escape cancels without creating rods",[]{
        Model m;Canvas c(&m);c.resize(900,650);c.show();settle();c.fit();c.setTool("template_triangle");const auto start=c.toScreen({0,0}),end=c.toScreen({3,2});QTest::mousePress(&c,Qt::LeftButton,Qt::NoModifier,start.toPoint());QMouseEvent move(QEvent::MouseMove,end,c.mapToGlobal(end.toPoint()),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(&c,&move);settle();require(c.templatePreview().has_value());capture(&c,"template-live-preview.png");QTest::keyClick(&c,Qt::Key_Escape);QTest::mouseRelease(&c,Qt::LeftButton,Qt::NoModifier,end.toPoint());settle();require(m.members.isEmpty()&&!c.templatePreview());
    });
    test("palette MIME drag enter move drop creates the default template through the real receiver",[]{
        MainWindow w(true);w.show();settle();action(w,"简支梁");settle();auto*c=child<Canvas>(&w,"modelCanvas");c->fit();settle();require(deliverTemplate(*c,"triangle",c->toScreen({0,1})));require(saved().members.size()==4&&saved().nodes.size()==5&&saved().node("N3").p==QPointF(0,1));close(saved().length("M2"),6);require(c->selectedItems().size()==3&&!c->templatePreview());capture(&w,"template-dropped.png");undo(w);require(saved().members.size()==1);
    });
    test("drag-leave clears template previews and unrelated MIME data is ignored",[]{
        Model m;Canvas c(&m);c.resize(800,600);c.show();settle();QMimeData mime;mime.setData("application/x-rod-studio-template","square");QDragEnterEvent enter(QPointF(100,100),Qt::CopyAction,&mime,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(&c,&enter);require(enter.isAccepted()&&c.templatePreview());QDragLeaveEvent leave;QApplication::sendEvent(&c,&leave);require(!c.templatePreview());QMimeData unrelated;unrelated.setText("square");QDragEnterEvent bad(QPointF(100,100),Qt::CopyAction,&unrelated,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(&c,&bad);require(!bad.isAccepted()&&m.members.isEmpty());
    });
    test("template defaults and triangular apex remain snapped after zooming out",[]{
        Model m;Canvas c(&m);c.resize(900,650);c.show();settle();c.fit();c.zoom(.12);settle();QMimeData mime;mime.setData("application/x-rod-studio-template","triangle");const auto pixel=c.toScreen({.7,.8});QDragEnterEvent enter(pixel,Qt::CopyAction,&mime,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(&c,&enter);const auto p=c.templatePreview();require(p.has_value());for(const auto&point:QVector<QPointF>{p->origin,p->origin+QPointF(p->width,0),p->origin+QPointF(p->width/2,p->height)}){close(point.x()/c.gridStep(),std::round(point.x()/c.gridStep()));close(point.y()/c.gridStep(),std::round(point.y()/c.gridStep()));}
    });
    test("two-click rod drawing snaps both endpoints to actual visible grid intersections",[]{
        Model m;Canvas c(&m);c.resize(900,650);c.show();settle();c.fit();c.setTool("member");c.onMember=[&](QPointF a,QPointF b){m.addMember(a,b);return true;};QTest::mouseClick(&c,Qt::LeftButton,Qt::NoModifier,c.toScreen({.12,.13}).toPoint());QTest::mouseClick(&c,Qt::LeftButton,Qt::NoModifier,c.toScreen({3.97,.08}).toPoint());settle();require(m.node("N1").p==QPointF(0,0)&&m.node("N2").p==QPointF(4,0));capture(&c,"rod-grid-horizontal.png");
    });
    test("press-drag rod drawing creates a single straight rod and can be undone",[]{
        MainWindow w(true);w.show();settle();action(w,"简支梁");settle();auto*c=child<Canvas>(&w,"modelCanvas");c->fit();settle();child<QPushButton>(&w,"tool_member")->click();screenDrag(*c,c->toScreen({1.1,1.1}),c->toScreen({4.1,1.16}));require(saved().members.size()==2);const auto model=saved();const auto bar=model.members.last();require(model.node(bar.a).p==QPointF(1,1)&&model.node(bar.b).p==QPointF(4,1));undo(w);require(saved().members.size()==1);
    });
    test("grid snapping follows the coarse grid visible after zooming out",[]{
        Model m;Canvas c(&m);c.resize(900,650);c.show();settle();c.fit();c.zoom(.08);c.setTool("member");const double step=c.gridStep();require(step>.5);c.onMember=[&](QPointF a,QPointF b){m.addMember(a,b);return true;};screenDrag(c,c.toScreen({.15*step,.1*step}),c.toScreen({3.12*step,.08*step}));require(m.members.size()==1);for(const auto&n:m.nodes){close(n.p.x()/step,std::round(n.p.x()/step));close(n.p.y()/step,std::round(n.p.y()/step));}close(m.node("N2").p.y(),m.node("N1").p.y());
    });
    test("automatic vertical alignment prevents near-vertical freehand rods",[]{
        Model m;Canvas c(&m);c.resize(900,650);c.show();settle();c.fit();c.setTool("member");c.onMember=[&](QPointF a,QPointF b){m.addMember(a,b);return true;};screenDrag(c,c.toScreen({0,0}),c.toScreen({.1,3.9}));require(m.node("N1").p==QPointF(0,0)&&m.node("N2").p==QPointF(0,4));
    });
    test("Shift forces an orthogonal rod while Alt permits an inclined grid-to-grid rod",[]{
        for(bool free:{false,true}){Model m;Canvas c(&m);c.resize(900,650);c.show();settle();c.fit();c.setTool("member");c.onMember=[&](QPointF a,QPointF b){m.addMember(a,b);return true;};const auto target=free?QPointF(4,.26):QPointF(4,1.5);screenDrag(c,c.toScreen({0,0}),c.toScreen(target),free?Qt::AltModifier:Qt::ShiftModifier);require(m.members.size()==1);close(m.node("N2").p.y(),free?.5:0);close(m.node("N2").p.x(),4);}
    });
    test("existing off-grid nodes stay connected at their exact coordinates",[]{
        Model m;m.addMember({.3,.3},{2.3,.3});Canvas c(&m);c.resize(900,650);c.show();settle();c.fit();c.setTool("member");c.onMember=[&](QPointF a,QPointF b){m.addMember(a,b);return true;};screenDrag(c,c.toScreen({2.3,.3}),c.toScreen({4,.34}));require(m.nodes.size()==3&&m.degree("N2")==2);close(m.node("N2").p.x(),2.3);close(m.node("N3").p.y(),.3);
    });
    test("grid snapping can be disabled for precise free-angle graphical input",[]{
        Model m;Canvas c(&m);c.resize(900,650);c.show();settle();c.fit();c.setTool("member");c.snap=false;c.automaticAlignment=false;const auto first=c.toScreen({.13,.17}).toPoint(),last=c.toScreen({3.18,1.26}).toPoint();const auto expectedA=c.toWorld(first),expectedB=c.toWorld(last);c.onMember=[&](QPointF a,QPointF b){m.addMember(a,b);return true;};screenDrag(c,first,last);close(m.node("N1").p.x(),expectedA.x());close(m.node("N1").p.y(),expectedA.y());close(m.node("N2").p.x(),expectedB.x());close(m.node("N2").p.y(),expectedB.y());
    });
    test("numeric-reference drawing snaps in actual meter grid units",[]{
        Model m;m.setCoordinateOptions(true,"a",2);Canvas c(&m);c.resize(900,650);c.show();settle();c.fit();c.setTool("member");const double step=c.gridStep();close(step*m.coordinateScale(),.5);c.onMember=[&](QPointF a,QPointF b){m.addMember(a,b);return true;};screenDrag(c,c.toScreen({.03,.04}),c.toScreen({1.48,.02}));require(m.node("N1").p==QPointF(0,0));close(m.node("N2").p.x()*m.coordinateScale(),3);close(m.node("N2").p.y(),0);
    });
    test("Escape cancels a rod drag without leaving a start point or creating geometry",[]{
        Model m;Canvas c(&m);c.resize(900,650);c.show();settle();c.fit();c.setTool("member");c.onMember=[&](QPointF a,QPointF b){m.addMember(a,b);return true;};const auto a=c.toScreen({0,0}),b=c.toScreen({4,.1});QTest::mousePress(&c,Qt::LeftButton,Qt::NoModifier,a.toPoint());QMouseEvent move(QEvent::MouseMove,b,c.mapToGlobal(b.toPoint()),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(&c,&move);QTest::keyClick(&c,Qt::Key_Escape);QTest::mouseRelease(&c,Qt::LeftButton,Qt::NoModifier,b.toPoint());settle();require(m.members.isEmpty());
    });
    test("moment display switches decimal coefficients without changing symbolic results",[]{
        AppViewGuard guard;auto m=Model::example("symbol_point");const auto before=m.toJson();ShearDialog d(m,"M1",nullptr,true);d.show();settle();auto*mode=child<QComboBox>(&d,"resultNumberMode");mode->setCurrentIndex(0);settle();auto*table=child<QTableWidget>(&d,"shearReactions");require(table->item(0,4)->text()=="0.5*F");mode->setCurrentIndex(1);settle();require(table->item(0,4)->text()=="F/2");mode->setCurrentIndex(0);settle();require(table->item(0,4)->text()=="0.5*F"&&m.toJson()==before);capture(&d,"moment-decimal-mode.png");
    });
    test("decimal migration happens once and respects a later explicit fraction choice",[]{
        AppViewGuard guard;QSettings().setValue("display/decimalDefaultV0160",false);DisplayFormat::setOptions(4,true);MainWindow first(true);first.show();settle();require(!DisplayFormat::preferFractions()&&DisplayFormat::decimals()==4);DisplayFormat::setOptions(4,true);DisplayFormat::save();MainWindow second(true);second.show();settle();require(DisplayFormat::preferFractions());
    });
    test("Backspace deletes selected objects while Delete no longer changes the model",[]{
        MainWindow w(true);w.show();settle();action(w,"弯矩示例 · 简支梁集中力");settle();auto*c=child<Canvas>(&w,"modelCanvas");c->fit();QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,c->toScreen({3,0}).toPoint());const auto before=saved().toJson();QTest::keyClick(c,Qt::Key_Delete);settle();require(saved().toJson()==before);QTest::keyClick(c,Qt::Key_Backspace);settle();require(saved().loads.isEmpty());undo(w);require(saved().toJson()==before);
    });
    test("Backspace inside a coordinate editor removes text and preserves the selected member",[]{
        MainWindow w(true);w.show();settle();action(w,"简支梁");settle();auto*tree=child<QTreeWidget>(&w,"modelTree");tree->setCurrentItem(tree->findItems("M1",Qt::MatchExactly|Qt::MatchRecursive).first());settle();const auto before=saved().toJson();auto*field=child<NumberEdit>(&w,"memberBx");field->setFocus();field->setText("61");field->setCursorPosition(2);QTest::keyClick(field,Qt::Key_Backspace);require(field->text()=="6"&&saved().toJson()==before);
    });
    test("inclined numeric dialog displays true-distance shear moment and axial curves",[]{
        auto m=Model::example("inclined_cantilever");ShearDialog d(m,"M1");d.show();settle();require(child<QLabel>(&d,"shearMessage")->text().isEmpty());
        const auto&r=*child<ShearChart>(&d,"shearChart")->result();close(r.length,5);close(r.valueAt(2),6);close(child<ShearChart>(&d,"axialChart")->result()->valueAt(2),-8);
        close(child<MomentChart>(&d,"momentChart")->result()->valueAt(2),-18);capture(&d,"inclined-shear.png");child<QTabWidget>(&d,"shearTabs")->setCurrentIndex(1);settle();capture(&d,"inclined-moment.png");
        child<QTabWidget>(&d,"shearTabs")->setCurrentIndex(7);settle();capture(&d,"inclined-axial.png");
    });
    test("inclined uniform stations include true-distance XY mapping and Y-only roller reactions",[]{
        Model m;m.addMember({0,0},{3,4});m.setSupport("N1","pin");m.setSupport("N2","roller");Load q;q.type="uniform";q.memberId="M1";q.qy=-2;m.addLoad(q);ShearDialog d(m);d.show();settle();
        const auto&r=*child<MomentChart>(&d,"momentChart")->result();close(r.shear.length,5);close(r.valueAt(2.5),3.75);auto*stations=child<QTableWidget>(&d,"shearStations");require(stations->rowCount()==3);close(stations->item(1,0)->text().toDouble(),2.5);close(stations->item(1,1)->text().toDouble(),1.5);close(stations->item(1,2)->text().toDouble(),2);
        auto*reactions=child<QTableWidget>(&d,"shearReactions");require(reactions->rowCount()==2);close(reactions->item(1,3)->text().toDouble(),0);close(reactions->item(1,4)->text().toDouble(),5);
    });
    test("inclined whole-chain quick-fill includes hinge and ordered member ranges",[]{
        ShearDialog d(Model::example("inclined_chain"),"M2",nullptr,true);d.show();settle();require(child<QComboBox>(&d,"shearMember")->currentData().toString().startsWith("chain:"));
        const auto&r=*child<MomentChart>(&d,"momentChart")->result();close(r.shear.length,10);require(r.shear.spans.size()==2&&r.shear.boundaries[0].hinge);close(r.valueAt(5,false),0);close(r.valueAt(5,true),0);require(child<QLabel>(&d,"diagramQueryPath")->text().contains("内铰 N2"));capture(&d,"inclined-chain-moment.png");
    });
    test("inclined symbolic formulas parameter preview and original model stay consistent",[]{
        auto m=Model::example("inclined_symbolic");const auto before=m.toJson();ShearDialog d(m,"M1",nullptr,true);d.show();settle();auto*page=child<SymbolicChartPage>(&d,"symbolMomentPage");require(page->result()&&page->combinedCurve());require(page->result()->distanceText(5)=="5*a");
        auto*tabs=child<QTabWidget>(&d,"shearTabs");tabs->setCurrentIndex(5);settle();type(child<NumberEdit>(&d,"symbolicSection"),"2*a");child<QPushButton>(&d,"symbolicSectionCompute")->click();require(child<QLabel>(&d,"symbolicSectionResult")->text().contains("F"));
        tabs->setCurrentIndex(6);settle();for(const auto&pair:QVector<QPair<QString,QString>>{{"a","2"},{"F","10"},{"q","3"},{"C","8"}})type(child<NumberEdit>(&d,qPrintable("parameter_"+pair.first)),pair.second);
        child<QPushButton>(&d,"symbolicPreview")->click();settle();require(child<QLabel>(&d,"shearMessage")->text().isEmpty());const auto&r=*child<MomentChart>(&d,"momentChart")->result();close(r.shear.length,10);close(r.valueAt(0),-142);capture(&d,"inclined-symbolic-preview.png");
        child<QPushButton>(&d,"symbolicShowCharts")->click();settle();require(page->isVisible()&&page->result()&&m.toJson()==before);capture(&d,"inclined-symbolic-moment.png");
    });
    test("inclined free-body and triangular hinge PNG exports contain solved forces",[]{
        const auto m=Model::example("inclined_triangle");FreeBodyDialog d(m,"M2");d.show();settle();for(const auto&b:d.diagrams())require(b.solved&&b.equilibrium);const auto&body=*child<FreeBodyView>(&d,"freeBodyView")->body();close(body.length,5);require(body.error.isEmpty());capture(&d,"inclined-member-free-body.png");
        QTemporaryDir output;require(d.saveCurrentPng(output.filePath("slope.png")));require(!QImage(output.filePath("slope.png")).isNull());JointFreeBodyDialog joint(m,"N3");joint.show();settle();const auto&b=*child<JointFreeBodyView>(&joint,"jointFreeBodyView")->body();require(b.solved&&b.equilibrium&&b.members.size()==2&&b.error.isEmpty());require(joint.saveCurrentPng(output.filePath("hinge.png")));require(!QImage(output.filePath("hinge.png")).isNull());capture(&joint,"inclined-triangle-hinge.png");
    });
    test("main window inclined examples open diagrams with every connected member included",[]{
        MainWindow w(true);w.show();settle();action(w,"斜杆示例 · 3-4-5 悬臂");settle();require(saved().members.size()==1&&w.windowTitle().contains("v0.18.0"));
        dialogAction([&]{action(w,"弯矩图");},[](QDialog*d){const auto&r=*child<MomentChart>(d,"momentChart")->result();close(r.valueAt(0),-30);require(r.shear.componentMembers==1);d->reject();});
        MainWindow triangle(true);triangle.show();settle();action(triangle,"斜杆示例 · 三角形铰接");settle();require(saved().members.size()==3);dialogAction([&]{action(triangle,"受力分析图");},[](QDialog*d){for(const auto&b:dynamic_cast<FreeBodyDialog*>(d)->diagrams())require(b.solved&&b.equilibrium);d->reject();});capture(&triangle,"inclined-triangle-model.png");
    });
    test("reversing slope coordinates updates graph without a stale axis restriction",[]{
        ShearDialog d(Model::example("inclined_cantilever"));d.show();settle();type(child<NumberEdit>(&d,"shearAx"),"3");type(child<NumberEdit>(&d,"shearAy"),"4");type(child<NumberEdit>(&d,"shearBx"),"0");type(child<NumberEdit>(&d,"shearBy"),"0");child<QPushButton>(&d,"shearCompute")->click();settle();
        require(child<QLabel>(&d,"shearMessage")->text().isEmpty());close(child<ShearChart>(&d,"shearChart")->result()->valueAt(2),6);close(child<ShearChart>(&d,"axialChart")->result()->valueAt(2),-8);close(child<MomentChart>(&d,"momentChart")->result()->valueAt(2),12);
    });
    test("Shift drag creates a genuinely equilateral triangle without rounding its height to the grid",[]{
        Model m;Canvas c(&m);c.resize(900,650);c.show();settle();c.fit();c.setTool("template_triangle");c.onTemplate=[&](const TemplatePlacement&p){m.addStructure(p.type,p.origin,p.width,p.height,true,true,p.inverted,true);return true;};
        screenDrag(c,c.toScreen({0,0}),c.toScreen({4,2}),Qt::ShiftModifier);require(m.members.size()==3);for(const auto&bar:m.members)close(m.length(bar.id),4);close(m.node("N3").p.y(),2*std::sqrt(3.));
    });
    test("Space switches the live triangle preview and auto-repeat does not flip it repeatedly",[]{
        Model m;Canvas c(&m);c.resize(900,650);c.show();settle();c.fit();c.setTool("template_triangle");c.onTemplate=[&](const TemplatePlacement&p){m.addStructure(p.type,p.origin,p.width,p.height,true,false,p.inverted);return true;};
        const auto a=c.toScreen({0,0}),b=c.toScreen({4,2});QTest::mousePress(&c,Qt::LeftButton,Qt::ShiftModifier,a.toPoint());QMouseEvent move(QEvent::MouseMove,b,c.mapToGlobal(b.toPoint()),Qt::NoButton,Qt::LeftButton,Qt::ShiftModifier);QApplication::sendEvent(&c,&move);QTest::keyClick(&c,Qt::Key_Space);settle();require(c.templatePreview()->inverted&&c.templatePreview()->equilateral);capture(&c,"triangle-equilateral-inverted-preview.png");
        QKeyEvent repeat(QEvent::KeyPress,Qt::Key_Space,Qt::NoModifier,QString(),true);QApplication::sendEvent(&c,&repeat);require(c.templatePreview()->inverted);QTest::mouseRelease(&c,Qt::LeftButton,Qt::ShiftModifier,b.toPoint());require(m.node("N1").p.y()>m.node("N3").p.y());for(const auto&bar:m.members)close(m.length(bar.id),4);
    });
    test("Space can toggle back to upright and Escape cancels the triangle",[]{
        Model m;Canvas c(&m);c.resize(900,650);c.show();settle();c.fit();c.setTool("template_triangle");QTest::mousePress(&c,Qt::LeftButton,Qt::NoModifier,c.toScreen({0,0}).toPoint());QTest::keyClick(&c,Qt::Key_Space);require(c.templatePreview()->inverted);QTest::keyClick(&c,Qt::Key_Space);require(!c.templatePreview()->inverted);QTest::keyClick(&c,Qt::Key_Escape);QTest::mouseRelease(&c,Qt::LeftButton,Qt::NoModifier,c.toScreen({4,2}).toPoint());require(m.members.isEmpty()&&!c.templatePreview());
    });
    test("Shift press and release change an ongoing template preview immediately",[]{
        Model m;Canvas c(&m);c.resize(900,650);c.show();settle();c.fit();c.setTool("template_triangle");const auto a=c.toScreen({0,0}),b=c.toScreen({4,2});QTest::mousePress(&c,Qt::LeftButton,Qt::NoModifier,a.toPoint());QMouseEvent move(QEvent::MouseMove,b,c.mapToGlobal(b.toPoint()),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(&c,&move);close(c.templatePreview()->height,2);
        QTest::keyPress(&c,Qt::Key_Shift);close(c.templatePreview()->height,2*std::sqrt(3.));QTest::keyRelease(&c,Qt::Key_Shift);close(c.templatePreview()->height,2);QTest::keyClick(&c,Qt::Key_Escape);
    });
    test("ordinary Space dragging still pans the selection canvas",[]{
        auto m=Model::example("beam");const auto saved=m.toJson();Canvas c(&m);c.resize(900,650);c.show();settle();c.fit();const auto before=c.toScreen({0,0});QTest::keyPress(&c,Qt::Key_Space);screenDrag(c,{250,200},{310,230});QTest::keyRelease(&c,Qt::Key_Space);require(Model::distance(c.toScreen({0,0})-before,{60,30})<1);require(m.toJson()==saved);
    });
    test("template drop receiver handles Shift and Space even when a palette button has focus",[]{
        Model m;Canvas c(&m);c.resize(900,650);c.show();settle();c.fit();TemplateButton source("triangle");source.show();c.onTemplate=[&](const TemplatePlacement&p){m.addStructure(p.type,p.origin,p.width,p.height,true,false,p.inverted);return true;};QMimeData mime;mime.setData("application/x-rod-studio-template","triangle");const auto at=c.toScreen({0,0});QDragEnterEvent enter(at,Qt::CopyAction,&mime,Qt::LeftButton,Qt::ShiftModifier);QApplication::sendEvent(&c,&enter);require(enter.isAccepted());QTest::keyClick(&source,Qt::Key_Space);require(c.templatePreview()->inverted&&c.templatePreview()->equilateral);QDropEvent drop(at,Qt::CopyAction,&mime,Qt::LeftButton,Qt::ShiftModifier);QApplication::sendEvent(&c,&drop);require(drop.isAccepted()&&m.members.size()==3);for(const auto&bar:m.members)close(m.length(bar.id),6);require(m.node("N1").p.y()>m.node("N3").p.y());
    });
    test("two nearby dragged templates snap to an exact four-node parallelogram and undo once",[]{
        MainWindow w(true);w.show();settle();action(w,"简支梁");settle();auto*c=child<Canvas>(&w,"modelCanvas");child<TemplateButton>(&w,"palette_triangle")->click();c->zoom(.7);screenDrag(*c,c->toScreen({0,2}),c->toScreen({4,4}),Qt::ShiftModifier);const auto before=saved().toJson();c->zoom(.7);child<TemplateButton>(&w,"palette_triangle")->click();const auto a=c->toScreen({2,2}),b=c->toScreen({6,4});QTest::mousePress(c,Qt::LeftButton,Qt::ShiftModifier,a.toPoint());QMouseEvent move(QEvent::MouseMove,b,c->mapToGlobal(b.toPoint()),Qt::NoButton,Qt::LeftButton,Qt::ShiftModifier);QApplication::sendEvent(c,&move);QTest::keyClick(c,Qt::Key_Space);settle();require(c->templatePreview()->snappedNodes.size()==2);capture(c,"triangle-two-node-snap-preview.png");QTest::mouseRelease(c,Qt::LeftButton,Qt::ShiftModifier,b.toPoint());settle();const auto m=saved();require(m.nodes.size()==6&&m.members.size()==6);require(m.node("N4").hinge&&m.degree("N4")==3);capture(&w,"two-triangles-four-node-parallelogram.png");undo(w);require(saved().toJson()==before);action(w,"重做");settle();require(saved().nodes.size()==6&&saved().members.size()==6);
    });
    test("node snap switch changes preview magnetism independently of the grid",[]{
        Model m;m.addMember({.13,.27},{3.13,.27});Canvas c(&m);c.resize(900,650);c.show();settle();c.fit();c.snap=false;c.setTool("template_triangle");const auto pixel=c.toScreen({.17,.30});QTest::mousePress(&c,Qt::LeftButton,Qt::NoModifier,pixel.toPoint());require(c.templatePreview()->snappedNodes.contains("N1"));c.nodeSnapping=false;require(c.templatePreview()->snappedNodes.isEmpty());QTest::keyClick(&c,Qt::Key_Escape);
        MainWindow w(true);w.show();settle();auto*toggle=child<QAction>(&w,"nodeSnapJoin");require(toggle->isChecked());toggle->setChecked(false);require(!child<Canvas>(&w,"modelCanvas")->nodeSnapping);
    });
    test("moving an already selected triangle snaps and joins its nodes and duplicate edge",[]{
        Model m;m.addStructure("triangle",{},4,2*std::sqrt(3.),true,true);const auto ids=m.addStructure("triangle",{12,0},4,2*std::sqrt(3.),true,false,true);Canvas c(&m);c.resize(1150,700);c.show();settle();c.fit();c.snap=false;c.selectionTarget="geometry";for(const auto&id:ids)c.selections<<Selection{"member",id};c.selection=c.selections.last();int moved=0;c.onMoveGroup=[&](QVector<Selection>items,QPointF delta){++moved;c.selections=SelectionEditor::translate(m,items,delta,true);c.selection=c.selections.last();};drag(c,{14,2*std::sqrt(3.)},{4.04,2*std::sqrt(3.)+.03});require(moved==1&&m.nodes.size()==4&&m.members.size()==5);m.validate();
    });
    test("free rectangle drag has independent width and height while Shift keeps a square",[]{
        Model m;Canvas c(&m);c.resize(900,650);c.show();settle();c.fit();c.setTool("template_square");c.onTemplate=[&](const TemplatePlacement&p){m.addStructure(p.type,p.origin,p.width,p.height,false,false);return true;};screenDrag(c,c.toScreen({0,0}),c.toScreen({4,2}));require(m.members.size()==4);close(m.length("M1"),4);close(m.length("M2"),2);capture(&c,"rectangle-free-drag.png");
    });
    test("dragging a selected rectangle boundary changes width preserves right angles and undoes once",[]{
        MainWindow w(true);w.show();settle();action(w,"简支梁");settle();auto*c=child<Canvas>(&w,"modelCanvas");child<TemplateButton>(&w,"palette_square")->click();c->zoom(.7);screenDrag(*c,c->toScreen({0,2}),c->toScreen({4,5}));const auto before=saved().toJson();require(c->selectedItems().size()==4);c->selectionTarget="geometry";drag(*c,{4,3.5},{6,4});settle();const auto m=saved();close(m.length("M2"),6);close(m.length("M3"),3);close(m.length("M4"),6);close(m.length("M5"),3);capture(&w,"rectangle-boundary-resized.png");undo(w);require(saved().toJson()==before);
    });
    test("dragging the top boundary changes only rectangle height and Esc cancels preview",[]{
        Model m;m.addStructure("rectangle",{},4,3,false,false);Canvas c(&m);c.resize(900,650);c.show();settle();c.fit();c.selectionTarget="geometry";int resized=0;c.onResizeEdge=[&](QString id,QPointF delta){++resized;SelectionEditor::translate(m,{{"member",id}},delta);};drag(c,{2,3},{2.8,5});close(m.length("M1"),4);close(m.length("M2"),5);require(resized==1);const auto saved=m.toJson();const auto a=c.toScreen({4,2.5}),b=c.toScreen({6,2.5});QTest::mousePress(&c,Qt::LeftButton,Qt::NoModifier,a.toPoint());QMouseEvent move(QEvent::MouseMove,b,c.mapToGlobal(b.toPoint()),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(&c,&move);QTest::keyClick(&c,Qt::Key_Escape);QTest::mouseRelease(&c,Qt::LeftButton,Qt::NoModifier,b.toPoint());require(m.toJson()==saved&&resized==1);
    });
    test("invalid rectangle inversion is rejected before committing geometry",[]{
        Model m;m.addStructure("rectangle",{},4,3,false,false);const auto saved=m.toJson();Canvas c(&m);c.resize(900,650);c.show();settle();c.fit();c.selectionTarget="geometry";int resized=0;c.onResizeEdge=[&](QString,QPointF){++resized;};drag(c,{4,1.5},{-1,1.5});require(resized==0&&m.toJson()==saved);
    });
    test("Alt drag on a whole selected rectangle retains whole-structure translation",[]{
        Model m;const auto ids=m.addStructure("rectangle",{},4,3,false,false);Canvas c(&m);c.resize(900,650);c.show();settle();c.fit();for(const auto&id:ids)c.selections<<Selection{"member",id};c.selection=c.selections.last();int moved=0;c.onMoveGroup=[&](QVector<Selection>items,QPointF delta){++moved;SelectionEditor::translate(m,items,delta);};screenDrag(c,c.toScreen({4,1.5}),c.toScreen({5,2.5}),Qt::AltModifier);require(moved==1);close(m.node("N1").p.x(),1);close(m.node("N1").p.y(),1);close(m.length("M1"),4);close(m.length("M2"),3);
    });
    test("rectangle precision dialog accepts independent dimensions",[]{
        MainWindow w(true);w.show();settle();action(w,"简支梁");settle();dialogAction([&]{action(w,"四杆矩形");},[](QDialog*d){type(child<NumberEdit>(d,"templateOriginX"),"10");type(child<NumberEdit>(d,"templateOriginY"),"0");type(child<NumberEdit>(d,"templateWidth"),"6");type(child<NumberEdit>(d,"templateHeight"),"2");child<QCheckBox>(d,"templateSupports")->setChecked(false);accept(d);});close(saved().length("M2"),6);close(saved().length("M3"),2);
    });
    int failures=0;for(const auto&t:tests){try{t.second();std::cout<<"PASS "<<t.first.toStdString()<<std::endl;}catch(const std::exception&e){++failures;std::cerr<<"FAIL "<<t.first.toStdString()<<": "<<e.what()<<std::endl;}settle();}
    if(!qEnvironmentVariable("RODSTUDIO_TEST_PREVIEW_DIR").isEmpty()){
        MainWindow preview(true);preview.show();settle();auto*c=static_cast<Canvas*>(preview.findChild<QWidget*>("modelCanvas"));c->fit();
        QTest::mouseClick(c,Qt::LeftButton,Qt::NoModifier,c->toScreen({0,2}).toPoint());settle();capture(&preview,"member-properties.png");
        dialogAction([&]{child<QPushButton>(&preview,"precise_moment")->click();},[](QDialog*d){child<QComboBox>(d,"loadPositionMode")->setCurrentIndex(1);settle();capture(d,"numeric-moment.png");d->reject();});
        for(auto dir:{"left","right","up","down"}){Model m;m.name=QString::fromLatin1(dir);m.addMember({0,0},QString(dir)=="up"||QString(dir)=="down"?QPointF(0,4):QPointF(4,0));QString fixed=QString(dir)=="up"||QString(dir)=="right"?"N2":"N1";m.setSupport(fixed,"fixed");m.setSupportDirection(fixed,dir);Canvas canvas(&m);canvas.resize(700,500);canvas.show();settle();canvas.fit();capture(&canvas,qPrintable(QString("fixed-%1.png").arg(dir)));}
    }
    std::cout<<tests.size()<<" interaction tests, "<<failures<<" failures"<<std::endl;return failures?1:0;
}
