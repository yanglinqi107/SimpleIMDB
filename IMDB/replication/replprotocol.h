/**
 * @file replprotocol.h
 * @brief 主从复制线协议（REPL/CTRL 帧）
 */

#ifndef REPLPROTOCOL_H
#define REPLPROTOCOL_H

#include <QString>
#include <QStringList>
#include <QByteArray>
#include "wal/walentry.h"

enum ReplMessageType
{
    REPL_MSG_UNKNOWN = 0,
    REPL_MSG_REPL    = 1,
    REPL_MSG_CTRL    = 2
};

struct ReplMessage
{
    ReplMessageType type;
    QString         ctrlCmd;
    qint64          seq;
    qint64          epoch;
    WalEntry        entry;
    QStringList     params;
};

class ReplProtocol
{
public:
    static QString encodeRepl(qint64 seq, qint64 epoch, const WalEntry& entry);
    static QString encodeCtrl(const QString& cmd, const QStringList& params);
    static QString encodeAck(qint64 seq);
    static QString encodeHello(const QString& slaveId, qint64 lastSeq, qint64 epoch);
    static QString encodeReady(qint64 masterSeq, qint64 epoch, int walSyncedCount = -1);
    static QString encodeCheckpoint(qint64 epoch, int walSyncedCount);

    static bool parseLine(const QString& line, ReplMessage& out);
    static bool buildWalEntryFromRepl(const ReplMessage& msg, WalEntry& entry);
};

#endif // REPLPROTOCOL_H
