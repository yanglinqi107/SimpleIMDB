/**
 * @file replstate.h
 * @brief 复制与角色运行时状态
 */

#ifndef REPLSTATE_H
#define REPLSTATE_H

#include <QString>
#include <QMutex>
#include <QtGlobal>

/**
 * @brief 节点复制角色
 */
enum ReplicationRole
{
    REPL_ROLE_STANDALONE = 0,
    REPL_ROLE_MASTER     = 1,
    REPL_ROLE_SLAVE      = 2
};

/**
 * @brief 全局复制状态（单进程单例）
 */
class ReplState
{
public:
    static ReplState& instance();

    void setDataDir(const QString& dir);
    bool load();
    bool save() const;

    ReplicationRole role() const;
    void setRole(ReplicationRole role);

    QString roleString() const;
    void setRoleFromString(const QString& mode);

    qint64 epoch() const;
    void setEpoch(qint64 epoch);
    qint64 incrementEpoch();

    qint64 nextSeq() const;
    qint64 allocateSeq();
    void setNextSeq(qint64 seq);

    qint64 lastAppliedSeq() const;
    void setLastAppliedSeq(qint64 seq);

    qint64 lastKnownMasterSeq() const;
    void setLastKnownMasterSeq(qint64 seq);

    bool isReadOnly() const;
    void setReadOnly(bool readOnly);

    bool canWrite() const;

    QString nodeId() const;
    void setNodeId(const QString& id);

private:
    ReplState();
    ReplState(const ReplState&);
    ReplState& operator=(const ReplState&);

    QString metaFilePath() const;

    mutable QMutex m_mutex;
    QString        m_dataDir;
    QString        m_nodeId;
    ReplicationRole m_role;
    qint64         m_epoch;
    qint64         m_nextSeq;
    qint64         m_lastAppliedSeq;
    qint64         m_lastKnownMasterSeq;
    bool           m_readOnly;
};

#endif // REPLSTATE_H
