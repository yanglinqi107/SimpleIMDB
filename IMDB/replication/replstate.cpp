/**
 * @file replstate.cpp
 */

#include "replstate.h"
#include <QFile>
#include <QTextStream>
#include <QDir>
#include <QMutexLocker>
#include "common/logger.h"
#include "common/utils.h"

ReplState& ReplState::instance()
{
    static ReplState s;
    return s;
}

ReplState::ReplState()
    : m_role(REPL_ROLE_STANDALONE)
    , m_epoch(1)
    , m_nextSeq(1)
    , m_lastAppliedSeq(0)
    , m_lastKnownMasterSeq(0)
    , m_readOnly(false)
{
}

void ReplState::setDataDir(const QString& dir)
{
    QMutexLocker locker(&m_mutex);
    m_dataDir = dir;
}

QString ReplState::metaFilePath() const
{
    return m_dataDir + "/replication/repl.meta";
}

bool ReplState::load()
{
    QMutexLocker locker(&m_mutex);
    QString path = metaFilePath();
    QFile file(path);
    if (!file.exists())
    {
        return true;
    }
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        LOG_WARN(QString("无法读取复制元数据: %1").arg(path));
        return false;
    }
    QTextStream in(&file);
    while (!in.atEnd())
    {
        QString line = in.readLine().trimmed();
        if (line.isEmpty() || !line.contains('='))
        {
            continue;
        }
        QString key = line.section('=', 0, 0).trimmed();
        QString val = line.section('=', 1).trimmed();
        if (key == "epoch")
        {
            m_epoch = val.toLongLong();
        }
        else if (key == "next_seq")
        {
            m_nextSeq = val.toLongLong();
        }
        else if (key == "last_applied")
        {
            m_lastAppliedSeq = val.toLongLong();
        }
        else if (key == "last_master_seq")
        {
            m_lastKnownMasterSeq = val.toLongLong();
        }
        else if (key == "node_id")
        {
            m_nodeId = val;
        }
    }
    file.close();
    LOG_INFO(QString("复制元数据已加载: epoch=%1, next_seq=%2, last_applied=%3")
             .arg(m_epoch).arg(m_nextSeq).arg(m_lastAppliedSeq));
    return true;
}

bool ReplState::save() const
{
    QMutexLocker locker(&m_mutex);
    QString dirPath = m_dataDir + "/replication";
    Utils::createDirectory(dirPath);
    QFile file(metaFilePath());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate))
    {
        LOG_ERROR(QString("无法保存复制元数据: %1").arg(metaFilePath()));
        return false;
    }
    QTextStream out(&file);
    out << "node_id=" << m_nodeId << "\n";
    out << "epoch=" << m_epoch << "\n";
    out << "next_seq=" << m_nextSeq << "\n";
    out << "last_applied=" << m_lastAppliedSeq << "\n";
    out << "last_master_seq=" << m_lastKnownMasterSeq << "\n";
    file.close();
    return true;
}

ReplicationRole ReplState::role() const
{
    QMutexLocker locker(&m_mutex);
    return m_role;
}

void ReplState::setRole(ReplicationRole role)
{
    QMutexLocker locker(&m_mutex);
    m_role = role;
    m_readOnly = (role == REPL_ROLE_SLAVE);
}

QString ReplState::roleString() const
{
    switch (role())
    {
    case REPL_ROLE_MASTER: return "master";
    case REPL_ROLE_SLAVE: return "slave";
    default: return "standalone";
    }
}

void ReplState::setRoleFromString(const QString& mode)
{
    if (mode == "master")
    {
        setRole(REPL_ROLE_MASTER);
    }
    else if (mode == "slave")
    {
        setRole(REPL_ROLE_SLAVE);
    }
    else
    {
        setRole(REPL_ROLE_STANDALONE);
    }
}

qint64 ReplState::epoch() const
{
    QMutexLocker locker(&m_mutex);
    return m_epoch;
}

void ReplState::setEpoch(qint64 epoch)
{
    QMutexLocker locker(&m_mutex);
    m_epoch = epoch;
}

qint64 ReplState::incrementEpoch()
{
    QMutexLocker locker(&m_mutex);
    ++m_epoch;
    return m_epoch;
}

qint64 ReplState::nextSeq() const
{
    QMutexLocker locker(&m_mutex);
    return m_nextSeq;
}

qint64 ReplState::allocateSeq()
{
    QMutexLocker locker(&m_mutex);
    return m_nextSeq++;
}

void ReplState::setNextSeq(qint64 seq)
{
    QMutexLocker locker(&m_mutex);
    m_nextSeq = seq;
}

qint64 ReplState::lastAppliedSeq() const
{
    QMutexLocker locker(&m_mutex);
    return m_lastAppliedSeq;
}

void ReplState::setLastAppliedSeq(qint64 seq)
{
    QMutexLocker locker(&m_mutex);
    m_lastAppliedSeq = seq;
}

qint64 ReplState::lastKnownMasterSeq() const
{
    QMutexLocker locker(&m_mutex);
    return m_lastKnownMasterSeq;
}

void ReplState::setLastKnownMasterSeq(qint64 seq)
{
    QMutexLocker locker(&m_mutex);
    m_lastKnownMasterSeq = seq;
}

bool ReplState::isReadOnly() const
{
    QMutexLocker locker(&m_mutex);
    return m_readOnly;
}

void ReplState::setReadOnly(bool readOnly)
{
    QMutexLocker locker(&m_mutex);
    m_readOnly = readOnly;
}

bool ReplState::canWrite() const
{
    QMutexLocker locker(&m_mutex);
    return !m_readOnly && m_role != REPL_ROLE_SLAVE;
}

QString ReplState::nodeId() const
{
    QMutexLocker locker(&m_mutex);
    return m_nodeId;
}

void ReplState::setNodeId(const QString& id)
{
    QMutexLocker locker(&m_mutex);
    m_nodeId = id;
}
