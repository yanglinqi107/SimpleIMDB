/**
 * @file slaveereplicator.cpp
 */

#include "slaveereplicator.h"
#include "replication/replprotocol.h"
#include "replication/replstate.h"
#include "sql/executor.h"
#include "wal/walwriter.h"
#include "wal/walentry.h"
#include "wal/walmanager.h"
#include "wal/walsyncer.h"
#include "common/logger.h"

SlaveReplicator::SlaveReplicator(QObject* parent)
    : Replicator(parent)
    , m_masterPort(3307)
    , m_reconnectTimer(NULL)
    , m_reconnectInterval(5000)
    , m_reconnectCount(0)
    , m_executor(NULL)
    , m_walWriter(NULL)
    , m_walManager(NULL)
    , m_snapshotReady(false)
{
    m_reconnectTimer = new QTimer(this);
    connect(m_reconnectTimer, SIGNAL(timeout()), this, SLOT(onReconnectTimeout()));
}

SlaveReplicator::~SlaveReplicator()
{
    stop();
}

bool SlaveReplicator::start()
{
    LOG_ERROR("SlaveReplicator::start(): 需要主节点地址和复制端口");
    return false;
}

bool SlaveReplicator::start(const QString& masterHost, quint16 masterPort)
{
    if (m_running)
    {
        return false;
    }

    m_masterHost = masterHost;
    m_masterPort = masterPort;
    m_recvBuffer.clear();
    m_snapshotReady = false;

    m_socket = new QTcpSocket(this);
    connect(m_socket, SIGNAL(connected()), this, SLOT(onConnected()));
    connect(m_socket, SIGNAL(disconnected()), this, SLOT(onDisconnected()));
    connect(m_socket, SIGNAL(readyRead()), this, SLOT(onReadyRead()));
    connect(m_socket, SIGNAL(error(QAbstractSocket::SocketError)),
            this, SLOT(onError(QAbstractSocket::SocketError)));

    LOG_INFO(QString("连接到主节点复制端口: %1:%2").arg(masterHost).arg(masterPort));
    m_socket->connectToHost(masterHost, masterPort);

    if (!m_socket->waitForConnected(5000))
    {
        LOG_WARN(QString("连接主节点复制端口失败: %1，将后台重连")
                 .arg(m_socket->errorString()));
        startReconnectTimer();
        m_running = true;
        return true;
    }

    m_running = true;
    startHeartbeat(5000);
    // HELLO 仅在 onConnected() 中发送，避免 waitForConnected 与 connected 信号重复触发
    return true;
}

void SlaveReplicator::stop()
{
    stopHeartbeat();
    stopReconnectTimer();

    if (m_socket != NULL)
    {
        m_socket->disconnectFromHost();
        if (m_socket->state() != QAbstractSocket::UnconnectedState)
        {
            m_socket->waitForDisconnected(3000);
        }
        delete m_socket;
        m_socket = NULL;
    }

    m_running = false;
    m_recvBuffer.clear();
}

QString SlaveReplicator::getRole() const { return "slave"; }

QString SlaveReplicator::getPeerAddress() const
{
    if (m_socket != NULL && m_socket->state() == QAbstractSocket::ConnectedState)
    {
        return m_socket->peerAddress().toString();
    }
    return m_masterHost;
}

quint16 SlaveReplicator::getPeerPort() const
{
    if (m_socket != NULL && m_socket->state() == QAbstractSocket::ConnectedState)
    {
        return m_socket->peerPort();
    }
    return m_masterPort;
}

bool SlaveReplicator::isConnected() const
{
    return m_socket != NULL &&
           m_socket->state() == QAbstractSocket::ConnectedState;
}

void SlaveReplicator::setSqlExecutor(SqlExecutor* executor) { m_executor = executor; }
void SlaveReplicator::setWalWriter(WalWriter* writer) { m_walWriter = writer; }

void SlaveReplicator::setWalManager(WalManager* manager)
{
    m_walManager = manager;
}

void SlaveReplicator::setCheckpointFile(const QString& path)
{
    m_checkpointFile = path;
}

void SlaveReplicator::applyWalCheckpoint(int masterCount, qint64 epoch)
{
    if (m_checkpointFile.isEmpty())
    {
        return;
    }

    qint64 localEpoch = ReplState::instance().epoch();
    if (epoch < localEpoch)
    {
        return;
    }

    int localTotal = 0;
    if (m_walManager != NULL)
    {
        QList<WalEntry> entries = m_walManager->readAllWalFiles();
        localTotal = entries.size();
    }

    int safeCount = masterCount;
    if (localTotal > 0 && safeCount > localTotal)
    {
        LOG_WARN(QString("从库 checkpoint 滞后于主库: master=%1, local_wal=%2，暂设为 %2")
                 .arg(masterCount).arg(localTotal));
        safeCount = localTotal;
    }

    int current = 0;
    WalSyncer::readCheckpointFile(m_checkpointFile, current);
    if (safeCount <= current)
    {
        return;
    }

    if (WalSyncer::writeCheckpointFile(m_checkpointFile, safeCount))
    {
        LOG_INFO(QString("从库 WAL checkpoint 已同步: %1 (主库推送 %2, 本地 WAL %3 条)")
                 .arg(safeCount).arg(masterCount).arg(localTotal));
    }
    else
    {
        LOG_ERROR(QString("从库写入 checkpoint 失败: %1").arg(m_checkpointFile));
    }
}

void SlaveReplicator::handleCheckpoint(const ReplMessage& msg)
{
    if (msg.params.size() < 2)
    {
        return;
    }
    qint64 epoch = msg.params.at(0).toLongLong();
    int synced = msg.params.at(1).toInt();
    applyWalCheckpoint(synced, epoch);
}

bool SlaveReplicator::reconnect()
{
    if (m_socket == NULL)
    {
        m_socket = new QTcpSocket(this);
        connect(m_socket, SIGNAL(connected()), this, SLOT(onConnected()));
        connect(m_socket, SIGNAL(disconnected()), this, SLOT(onDisconnected()));
        connect(m_socket, SIGNAL(readyRead()), this, SLOT(onReadyRead()));
        connect(m_socket, SIGNAL(error(QAbstractSocket::SocketError)),
                this, SLOT(onError(QAbstractSocket::SocketError)));
    }

    m_socket->connectToHost(m_masterHost, m_masterPort);
    if (!m_socket->waitForConnected(5000))
    {
        return false;
    }
    return true;
}

void SlaveReplicator::onConnected()
{
    LOG_INFO(QString("已连接到主节点复制端口: %1:%2").arg(m_masterHost).arg(m_masterPort));
    m_running = true;
    m_reconnectCount = 0;
    stopReconnectTimer();
    startHeartbeat(5000);
    sendHello();
    emit masterConnected();
}

void SlaveReplicator::onDisconnected()
{
    LOG_WARN("与主节点复制连接断开");
    stopHeartbeat();
    startReconnectTimer();
    emit masterDisconnected();
}

void SlaveReplicator::onReadyRead()
{
    processLines();
}

void SlaveReplicator::onError(QAbstractSocket::SocketError error)
{
    if (m_socket == NULL)
    {
        return;
    }
    QString err = m_socket->errorString();
    if (error == QAbstractSocket::ConnectionRefusedError ||
        error == QAbstractSocket::RemoteHostClosedError)
    {
        LOG_DEBUG(QString("复制连接: %1").arg(err));
    }
    else
    {
        LOG_WARN(QString("复制 Socket 错误: %1").arg(err));
    }
    emit errorOccurred(err);
}

void SlaveReplicator::onReconnectTimeout()
{
    ++m_reconnectCount;
    LOG_DEBUG(QString("尝试重连主节点复制端口（第 %1 次）...").arg(m_reconnectCount));
    if (reconnect())
    {
        m_reconnectCount = 0;
    }
}

void SlaveReplicator::startReconnectTimer()
{
    if (m_reconnectTimer != NULL && !m_reconnectTimer->isActive())
    {
        m_reconnectTimer->start(m_reconnectInterval);
    }
}

void SlaveReplicator::stopReconnectTimer()
{
    if (m_reconnectTimer != NULL && m_reconnectTimer->isActive())
    {
        m_reconnectTimer->stop();
    }
}

void SlaveReplicator::sendHello()
{
    ReplState& state = ReplState::instance();
    QString hello = ReplProtocol::encodeHello(
        state.nodeId(),
        state.lastAppliedSeq(),
        state.epoch());
    sendData(hello);
}

void SlaveReplicator::processLines()
{
    if (m_socket == NULL)
    {
        return;
    }

    m_recvBuffer.append(m_socket->readAll());
    while (true)
    {
        int nl = m_recvBuffer.indexOf('\n');
        if (nl < 0)
        {
            break;
        }
        QString line = QString::fromUtf8(m_recvBuffer.left(nl)).trimmed();
        m_recvBuffer.remove(0, nl + 1);
        if (line.isEmpty())
        {
            continue;
        }

        if (line == "PING")
        {
            sendData("PONG");
            handleHeartbeat();
            continue;
        }
        if (line == "PONG")
        {
            handleHeartbeat();
            continue;
        }

        ReplMessage msg;
        if (!ReplProtocol::parseLine(line, msg))
        {
            emit dataReceived(line);
            emit dataSynced(line);
            continue;
        }

        if (msg.type == REPL_MSG_REPL)
        {
            handleReplMessage(msg);
        }
        else if (msg.type == REPL_MSG_CTRL && msg.ctrlCmd == "READY")
        {
            qint64 readyEpoch = ReplState::instance().epoch();
            if (msg.params.size() >= 1)
            {
                ReplState::instance().setLastKnownMasterSeq(msg.params.at(0).toLongLong());
            }
            if (msg.params.size() >= 2)
            {
                readyEpoch = msg.params.at(1).toLongLong();
                ReplState::instance().setEpoch(readyEpoch);
            }
            ReplState::instance().save();
            m_snapshotReady = true;
            if (msg.params.size() >= 3)
            {
                applyWalCheckpoint(msg.params.at(2).toInt(), readyEpoch);
            }
            LOG_INFO("从库复制快照/追平完成 (READY)");
        }
        else if (msg.type == REPL_MSG_CTRL && msg.ctrlCmd == "CHECKPOINT")
        {
            handleCheckpoint(msg);
        }
    }
}

void SlaveReplicator::handleReplMessage(const ReplMessage& msg)
{
    qint64 masterEpoch = ReplState::instance().epoch();
    if (msg.epoch < masterEpoch)
    {
        LOG_WARN(QString("忽略过期 epoch 的 REPL: seq=%1").arg(msg.seq));
        return;
    }
    if (msg.epoch > masterEpoch)
    {
        ReplState::instance().setEpoch(msg.epoch);
    }

    if (msg.seq <= ReplState::instance().lastAppliedSeq())
    {
        sendAck(msg.seq);
        return;
    }

    if (m_executor == NULL)
    {
        LOG_ERROR("SlaveReplicator: SqlExecutor 未设置");
        return;
    }

    WalEntry entry;
    if (!ReplProtocol::buildWalEntryFromRepl(msg, entry))
    {
        return;
    }

    if (!entry.validateChecksum())
    {
        entry.checksum = entry.calculateChecksum();
    }

    if (!m_executor->applyWalEntry(entry, true))
    {
        LOG_ERROR(QString("应用 REPL 失败: seq=%1").arg(msg.seq));
        return;
    }

    ReplState::instance().setLastAppliedSeq(msg.seq);
    ReplState::instance().save();
    sendAck(msg.seq);
    emit walEntryApplied(msg.seq);
}

void SlaveReplicator::sendAck(qint64 seq)
{
    sendData(ReplProtocol::encodeAck(seq));
}
