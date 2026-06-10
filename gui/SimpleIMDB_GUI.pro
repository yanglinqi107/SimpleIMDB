# SimpleIMDB GUI Client - Qt4.7
TEMPLATE = app
TARGET   = simpleimdb_gui
QT      += core network gui
QMAKE_CXXFLAGS += -std=c++98

SOURCES += main.cpp mainwindow.cpp imdbclient.cpp
HEADERS += mainwindow.h   imdbclient.h

CONFIG  += console
DESTDIR  = $$PWD
OBJECTS_DIR = $$PWD/obj
MOC_DIR     = $$PWD/moc
