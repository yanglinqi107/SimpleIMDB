# SimpleIMDB - 基于Qt4的内存数据库项目
# 支持持久化、主从复制、自动故障切换
# C++98兼容 + Qt4.7.1

TEMPLATE = app
TARGET = simpleimdb
QT += core network sql

# C++98标准
QMAKE_CXXFLAGS += -std=c++98

# 源文件
SOURCES += \
    main.cpp \
    config/config.cpp \
    common/logger.cpp \
    common/mutex.cpp \
    common/utils.cpp \
    sql/query.cpp \
    sql/sqlparser.cpp \
    sql/executor.cpp \
    network/tcpserver.cpp \
    network/tcpsocket.cpp \
    network/protocol.cpp \
    network/protocolparser.cpp \
    network/sessionhandler.cpp \
    storage/record.cpp \
    storage/index.cpp \
    storage/memorytable.cpp \
    wal/walentry.cpp \
    wal/walmanager.cpp \
    wal/walwriter.cpp \
    wal/walreader.cpp \
    wal/walsyncer.cpp \
    persistence/writeoperation.cpp \
    persistence/dbconnector.cpp \
    persistence/asyncwriter.cpp \
    persistence/healthchecker.cpp \
    replication/replicator.cpp \
    replication/masterreplicator.cpp \
    replication/slaveereplicator.cpp \
    replication/failovermanager.cpp \
    replication/replstate.cpp \
    replication/replprotocol.cpp \
    replication/rolemanager.cpp \
    replication/masterdiscovery.cpp

# 头文件
HEADERS += \
    config/config.h \
    common/logger.h \
    common/mutex.h \
    common/utils.h \
    common/datatypes.h \
    sql/query.h \
    sql/sqlparser.h \
    sql/executor.h \
    network/tcpserver.h \
    network/tcpsocket.h \
    network/protocol.h \
    network/protocolparser.h \
    network/sessionhandler.h \
    storage/record.h \
    storage/index.h \
    storage/memorytable.h \
    wal/walentry.h \
    wal/walmanager.h \
    wal/walwriter.h \
    wal/walreader.h \
    wal/walsyncer.h \
    persistence/writeoperation.h \
    persistence/dbconnector.h \
    persistence/asyncwriter.h \
    persistence/healthchecker.h \
    replication/replicator.h \
    replication/masterreplicator.h \
    replication/slaveereplicator.h \
    replication/failovermanager.h \
    replication/replstate.h \
    replication/replprotocol.h \
    replication/rolemanager.h \
    replication/masterdiscovery.h

# 配置文件
CONFIG_FILES += \
    config/default.ini

# Windows下控制台程序
CONFIG += console
CONFIG -= app_bundle

# 编译选项
DEFINES += QT_DEPRECATED_WARNINGS

# 调试信息
QMAKE_CXXFLAGS_DEBUG += -g
QMAKE_CXXFLAGS_RELEASE += -O2

# 输出目录
DESTDIR = $$PWD
OBJECTS_DIR = $$PWD/obj
MOC_DIR = $$PWD/moc
