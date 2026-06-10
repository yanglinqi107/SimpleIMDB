/**
 * @file failovermanager.h
 * @brief 从库侧自动故障检测与晋升触发
 */

#ifndef FAILOVERMANAGER_H
#define FAILOVERMANAGER_H

#include <QObject>
#include <QTimer>
#include <QString>

class SlaveReplicator;
class RoleManager;

/**
 * @brief 从库故障切换控制器（进程内，非独立哨兵）
 */
class FailoverManager : public QObject
{
    Q_OBJECT

public:
    explicit FailoverManager(QObject* parent = NULL);
    ~FailoverManager();

    void configureSlave(const QString& masterHost,
                        int masterBusinessPort,
                        int replicaPort);

    void setSlaveReplicator(SlaveReplicator* replicator);
    void setRoleManager(RoleManager* roleManager);
    void setReplicaPort(int port);

    bool startDetection(int checkIntervalMs,
                        int timeoutMs,
                        int maxFailures,
                        int cooldownMs,
                        qint64 maxLag);
    void stopDetection();

signals:
    void promoteTriggered();
    void masterProbeFailed();
    void masterProbeOk();

public slots:
    void onReplicationConnected();
    void onReplicationDisconnected();
    void onWalEntryApplied(qint64 seq);

private slots:
    void onCheckTimeout();
    void onProbeFinished();

private:
    void resetFailureCount();
    void incrementFailure();
    bool probeMasterBusinessPort();
    bool tryAutoPromote();

private:
    QString           m_masterHost;
    int               m_masterBusinessPort;
    int               m_replicaPort;
    SlaveReplicator*  m_slaveReplicator;
    RoleManager*      m_roleManager;

    QTimer*           m_checkTimer;
    int               m_timeoutMs;
    int               m_maxFailures;
    int               m_failureCount;
    int               m_cooldownMs;
    qint64            m_maxLag;
    qint64            m_lastPromoteMs;
    bool              m_replicationUp;
    bool              m_enabled;
};

#endif // FAILOVERMANAGER_H
