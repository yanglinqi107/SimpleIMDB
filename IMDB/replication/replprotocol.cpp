/**
 * @file replprotocol.cpp
 */

#include "replprotocol.h"

QString ReplProtocol::encodeRepl(qint64 seq, qint64 epoch, const WalEntry& entry)
{
    QString dataB64 = QString::fromLatin1(entry.data.toBase64());
    return QString("REPL|%1|%2|%3|%4|%5|%6")
           .arg(seq)
           .arg(epoch)
           .arg(static_cast<int>(entry.operation))
           .arg(entry.tableName)
           .arg(dataB64)
           .arg(entry.checksum);
}

QString ReplProtocol::encodeCtrl(const QString& cmd, const QStringList& params)
{
    QString line = QString("CTRL|%1").arg(cmd);
    for (int i = 0; i < params.size(); ++i)
    {
        line += "|" + params.at(i);
    }
    return line;
}

QString ReplProtocol::encodeAck(qint64 seq)
{
    return encodeCtrl("ACK", QStringList() << QString::number(seq));
}

QString ReplProtocol::encodeHello(const QString& slaveId, qint64 lastSeq, qint64 epoch)
{
    QStringList params;
    params << slaveId << QString::number(lastSeq) << QString::number(epoch);
    return encodeCtrl("HELLO", params);
}

QString ReplProtocol::encodeReady(qint64 masterSeq, qint64 epoch, int walSyncedCount)
{
    QStringList params;
    params << QString::number(masterSeq) << QString::number(epoch);
    if (walSyncedCount >= 0)
    {
        params << QString::number(walSyncedCount);
    }
    return encodeCtrl("READY", params);
}

QString ReplProtocol::encodeCheckpoint(qint64 epoch, int walSyncedCount)
{
    QStringList params;
    params << QString::number(epoch) << QString::number(walSyncedCount);
    return encodeCtrl("CHECKPOINT", params);
}

bool ReplProtocol::parseLine(const QString& line, ReplMessage& out)
{
    out = ReplMessage();
    out.type = REPL_MSG_UNKNOWN;
    QString trimmed = line.trimmed();
    if (trimmed.isEmpty())
    {
        return false;
    }

    QStringList parts = trimmed.split("|");
    if (parts.isEmpty())
    {
        return false;
    }

    if (parts.at(0) == "REPL" && parts.size() >= 7)
    {
        out.type = REPL_MSG_REPL;
        out.seq = parts.at(1).toLongLong();
        out.epoch = parts.at(2).toLongLong();
        out.entry.operation = static_cast<WalOperation>(parts.at(3).toInt());
        out.entry.tableName = parts.at(4);
        out.entry.data = QByteArray::fromBase64(parts.at(5).toLatin1());
        out.entry.checksum = static_cast<quint32>(parts.at(6).toUInt());
        out.entry.timestamp = QDateTime::currentDateTime();
        return true;
    }

    if (parts.at(0) == "CTRL" && parts.size() >= 2)
    {
        out.type = REPL_MSG_CTRL;
        out.ctrlCmd = parts.at(1);
        for (int i = 2; i < parts.size(); ++i)
        {
            out.params.append(parts.at(i));
        }
        return true;
    }

    return false;
}

bool ReplProtocol::buildWalEntryFromRepl(const ReplMessage& msg, WalEntry& entry)
{
    if (msg.type != REPL_MSG_REPL)
    {
        return false;
    }
    entry = msg.entry;
    return true;
}
