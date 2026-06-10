/**
 * @file failovermanager.cpp
 */

#include "failovermanager.h"
#include "replication/slaveereplicator.h"
#include "replication/rolemanager.h"
#include "replication/replstate.h"
#include "common/logger.h"
#include <QTcpSocket>
#include <QDateTime>

FailoverManager::FailoverManager(QObject* parent)
    : QObject(parent)
    , m_masterBusinessPort(3306)
    , m_replicaPort(3307)
    , m_slaveReplicator(NULL)
    , m_roleManager(NULL)
    , m_checkTimer(NULL)
    , m_timeoutMs(5000)
    , m_maxFailures(3)
    , m_failureCount(0)
    , m_cooldownMs(15000)
    , m_maxLag(1000)
    , m_lastPromoteMs(0)
    , m_replicationUp(false)
    , m_enabled(true)
{
    m_checkTimer = new QTimer(this);
    connect(m_checkTimer, SIGNAL(timeout()), this, SLOT(onCheckTimeout()));
}

FailoverManager::~FailoverManager()
{
    stopDetection();
}

void FailoverManager::configureSlave(const QString& masterHost,
                                     int masterBusinessPort,
                                     int replicaPort)
{
    m_masterHost = masterHost;
    m_masterBusinessPort = masterBusinessPort;
    m_replicaPort = replicaPort;
}

void FailoverManager::setSlaveReplicator(SlaveReplicator* replicator)
{
    m_slaveReplicator = replicator;
}

void FailoverManager::setRoleManager(RoleManager* roleManager)
{
    m_roleManager = roleManager;
}

void FailoverManager::setReplicaPort(int port)
{
    m_replicaPort = port;
}

bool FailoverManager::startDetection(int checkIntervalMs,
                                     int timeoutMs,
                                     int maxFailures,
                                     int cooldownMs,
                                     qint64 maxLag)
{
    m_timeoutMs = timeoutMs;
    m_maxFailures = maxFailures;
    m_cooldownMs = cooldownMs;
    m_maxLag = maxLag;
    m_checkTimer->start(checkIntervalMs);
    LOG_INFO(QString("从库故障检测已启动: interval=%1ms, maxFailures=%2")
             .arg(checkIntervalMs).arg(maxFailures));
    return true;
}

void FailoverManager::stopDetection()
{
    if (m_checkTimer->isActive())
    {
        m_checkTimer->stop();
    }
}

void FailoverManager::onReplicationConnected()
{
    m_replicationUp = true;
    resetFailureCount();
}

void FailoverManager::onReplicationDisconnected()
{
    m_replicationUp = false;
    incrementFailure();
}

void FailoverManager::onWalEntryApplied(qint64 seq)
{
    Q_UNUSED(seq);
}

void FailoverManager::resetFailureCount()
{
    m_failureCount = 0;
}

void FailoverManager::incrementFailure()
{
    ++m_failureCount;
    LOG_WARN(QString("主节点故障计数: %1/%2").arg(m_failureCount).arg(m_maxFailures));
}

bool FailoverManager::probeMasterBusinessPort()
{
    QTcpSocket socket;
    socket.connectToHost(m_masterHost, static_cast<quint16>(m_masterBusinessPort));
    if (!socket.waitForConnected(m_timeoutMs))
    {
        return false;
    }
    socket.write("PING\n");
    socket.waitForBytesWritten(1000);
    if (!socket.waitForReadyRead(m_timeoutMs))
    {
        socket.abort();
        return false;
    }
    QByteArray resp = socket.readAll();
    bool ok = resp.contains("PONG");
    socket.disconnectFromHost();
    if (socket.state() != QAbstractSocket::UnconnectedState)
    {
        socket.waitForDisconnected(500);
    }
    return ok;
}

void FailoverManager::onCheckTimeout()
{
    if (!m_enabled || ReplState::instance().role() != REPL_ROLE_SLAVE)
    {
        return;
    }

    bool replOk = (m_slaveReplicator != NULL && m_slaveReplicator->isConnected());
    bool bizOk = probeMasterBusinessPort();

    if (replOk && bizOk)
    {
        m_replicationUp = true;
        resetFailureCount();
        emit masterProbeOk();
        return;
    }

    m_replicationUp = replOk;

    if (!bizOk)
    {
        incrementFailure();
        emit masterProbeFailed();
    }
    else if (!replOk)
    {
        LOG_WARN("复制通道断开但主库业务端口仍可达，暂不自动晋升");
        return;
    }

    if (m_failureCount >= m_maxFailures)
    {
        tryAutoPromote();
    }
}

void FailoverManager::onProbeFinished()
{
}

bool FailoverManager::tryAutoPromote()
{
    qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now - m_lastPromoteMs < m_cooldownMs)
    {
        LOG_WARN("故障切换冷却中，跳过晋升");
        return false;
    }

    qint64 lag = ReplState::instance().lastKnownMasterSeq() -
                 ReplState::instance().lastAppliedSeq();
    if (lag < 0)
    {
        lag = 0;
    }
    if (lag > m_maxLag)
    {
        LOG_WARN(QString("复制滞后过大(%1 > %2)，暂不自动晋升").arg(lag).arg(m_maxLag));
        return false;
    }

    if (m_roleManager == NULL)
    {
        LOG_ERROR("RoleManager 未设置，无法晋升");
        return false;
    }

    LOG_WARN("满足自动故障切换条件，开始晋升为主节点...");
    m_lastPromoteMs = now;
    m_enabled = false;
    stopDetection();

    if (m_roleManager->promoteToMaster(m_replicaPort))
    {
        emit promoteTriggered();
        return true;
    }
    return false;
}
