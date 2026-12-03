QT += core gui widgets
CONFIG += c++17
TEMPLATE = app
TARGET = RodStudioCpp
SOURCES += src/structuretools.cpp src/canvasdisplay.cpp src/templatebutton.cpp src/selectioneditor.cpp src/labellayout.cpp src/jointdialog.cpp src/freebody.cpp src/freebodydialog.cpp src/displayformat.cpp src/dimensions.cpp src/displaysettings.cpp src/symbolicchart.cpp src/expression.cpp src/symbolic.cpp src/main.cpp src/model.cpp src/canvas.cpp src/window.cpp src/numberedit.cpp src/shear.cpp src/sheardialog.cpp src/moment.cpp src/momentchart.cpp
HEADERS += src/structuretools.h src/staticsnumeric.h src/canvasdisplay.h src/templatebutton.h src/selectioneditor.h src/labellayout.h src/jointdialog.h src/freebody.h src/freebodydialog.h src/diagramannotations.h src/displayformat.h src/dimensions.h src/displaysettings.h src/symbolicchart.h src/expression.h src/symbolic.h src/model.h src/canvas.h src/window.h src/numberedit.h src/shear.h src/sheardialog.h src/moment.h src/momentchart.h
INCLUDEPATH += src
DEFINES += RODSTUDIO_ENABLE_IMAGE_IMPORT=1
SOURCES += src/imageimportmodel.cpp src/imageimportdialog.cpp
HEADERS += src/imageimportmodel.h src/imageimportdialog.h
msvc: QMAKE_CXXFLAGS += /utf-8
