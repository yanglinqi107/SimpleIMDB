/**
 * @file masterreplicator.cpp
 */

#include "masterreplicator.h"
#include "replication/masterdiscovery.h"
#include "replication/replprotocol.h"
#include "replication/replstate.h"
#include "config/config.h"
#include "wal/walmanager.h"
#include "wal/walentry.h"
#include "wal/walsyncer.h"
#include "common/logger.h"
#include "common/utils.h"
#include <QHostAddress>

MasterReplicator::MasterReplicator(QObject* parent)
    : Replicator(parent)
    , m_server(NULL)
    , m_walManager(NULL)
    , m_walSyncer(NULL)
    , m_discoveryResponder(NULL)
{
}

MasterReplicator::~MasterReplicator()
{
    stop();
}

bool MasterReplicator::start()
{
    return start(3307);
}

bool MasterReplicator::start(int port)
{
    if (m_running)
    {
        return false;
    }

    m_server = new QTcpServer(this);
    connect(m_server, SIGNAL(newConnection()), this, SLOT(onNewConnection()));

    if (!m_server->listen(QHostAddress::Any, port))
    {
        LOG_ERROR(QString("主节点监听失败: %1, error=%2")
                  .arg(port).arg(m_server->errorString()));
        delete m_server;
        m_server = NULL;
        return false;
    }

    m_running = true;

    int discoveryPort = Config::getInstance().getValue("Replication", "DiscoveryPort", "3308").toInt();
    int businessPort = Config::getInstance().getValue("Replication", "MasterPort", "3306").toInt();
    QString nodeId = Config::getInstance().getValue("Replication", "NodeId", "node1").toString();

    m_discoveryResponder = new MasterDiscoveryResponder(this);
    if (!m_discoveryResponder->start(discoveryPort, port, businessPort, nodeId))
    {
        LOG_WARN("主库 UDP 发现应答启动失败，从库广播寻主可能不可用");
    }

    // 主库使用 QTcpServer 接受从库，无基类 m_socket；不启用心跳定时器（避免误报 Socket未打开）
    LOG_INFO(QString("主节点复制服务启动成功，监听端口: %1").arg(port));
    return true;
}

void MasterReplicator::stop()
{
    if (!m_running)
    {
        return;
    }

    QHashIterator<QString, QTcpSocket*> it(m_slaves);
    while (it.hasNext())
    {
        it.next();
        if (it.value() != NULL)
        {
            it.value()->disconnectFromHost();
            delete it.value();
        }
    }
    m_slaves.clear();
    m_recvBuffers.clear();

    if (m_discoveryResponder != NULL)
    {
        m_discoveryResponder->stop();
        delete m_discoveryResponder;
        m_discoveryResponder = NULL;
    }

    if (m_server != NULL)
    {
        m_server->close();
        delete m_server;
        m_server = NULL;
    }

    m_running = false;
    LOG_INFO("主节点复制服务已停止");
}

QString MasterReplicator::getRole() const { return "master"; }
QString MasterReplicator::getPeerAddress() const { return ""; }
quint16 MasterReplicator::getPeerPort() const { return 0; }

bool MasterReplicator::setWalManager(WalManager* manager)
{
    m_walManager = manager;
    return (manager != NULL);
}

void MasterReplicator::setWalSyncer(WalSyncer* syncer)
{
    m_walSyncer = syncer;
}

int MasterReplicator::currentWalSyncedCount() const
{
    if (m_walSyncer != NULL)
    {
        return m_walSyncer->getSyncedCount();
    }
    return 0;
}

void MasterReplicator::broadcastCheckpoint(int syncedCount)
{
    if (!m_running || m_slaves.isEmpty() || syncedCount < 0)
    {
        return;
    }
    qint64 epoch = ReplState::instance().epoch();
    QString line = ReplProtocol::encodeCheckpoint(epoch, syncedCount);
    syncData(line);
}

void MasterReplicator::onWalCheckpointUpdated(int syncedCount)
{
    broadcastCheckpoint(syncedCount);
}

void MasterReplicator::onWalEntryCommitted(const WalEntry& entry, qint64 seq)
{
    syncWalEntry(seq, ReplState::instance().epoch(), entry);
}

int MasterReplicator::syncWalEntry(qint64 seq, qint64 epoch, const WalEntry& entry)
{
    if (!m_running || m_slaves.isEmpty())
    {
        return 0;
    }

    QString line = ReplProtocol::encodeRepl(seq, epoch, entry);
    return syncData(line);
}

int MasterReplicator::syncData(const QString& data)
{
    if (!m_running)
    {
        return 0;
    }

    int successCount = 0;
    QString payload = data;
    if (!payload.endsWith("\n"))
    {
        payload += "\n";
    }
    QByteArray buffer = payload.toUtf8();

    QHashIterator<QString, QTcpSocket*> it(m_slaves);
    while (it.hasNext())
    {
        it.next();
        QTcpSocket* socket = it.value();
        if (socket != NULL && socket->state() == QAbstractSocket::ConnectedState)
        {
            if (socket->write(buffer) != -1)
            {
                ++successCount;
            }
        }
    }
    return successCount;
}

int MasterReplicator::getSlaveCount() const { return m_slaves.size(); }
QStringList MasterReplicator::getSlaveList() const { return m_slaves.keys(); }

void MasterReplicator::onNewConnection()
{
    if (m_server == NULL)
    {
        return;
    }

    QTcpSocket* socket = m_server->nextPendingConnection();
    if (socket == NULL)
    {
        return;
    }

    QString slaveId = addSlave(socket);
    LOG_INFO(QString("从节点连接: %1, slaveId=%2")
             .arg(socket->peerAddress().toString()).arg(slaveId));
    emit slaveConnected(slaveId);
}

void MasterReplicator::onSlaveDisconnected()
{
    QTcpSocket* socket = qobject_cast<QTcpSocket*>(sender());
    if (socket == NULL)
    {
        return;
    }

    QString slaveId;
    QHashIterator<QString, QTcpSocket*> it(m_slaves);
    while (it.hasNext())
    {
        it.next();
        if (it.value() == socket)
        {
            slaveId = it.key();
            break;
        }
    }

    if (!slaveId.isEmpty())
    {
        removeSlave(slaveId);
        LOG_INFO(QString("从节点断开连接: %1").arg(slaveId));
        emit slaveDisconnected(slaveId);
    }
}

void MasterReplicator::onSlaveMessage()
{
    QTcpSocket* socket = qobject_cast<QTcpSocket*>(sender());
    if (socket == NULL)
    {
        return;
    }

    QString slaveId;
    QHashIterator<QString, QTcpSocket*> it(m_slaves);
    while (it.hasNext())
    {
        it.next();
        if (it.value() == socket)
        {
            slaveId = it.key();
            break;
        }
    }

    if (!slaveId.isEmpty())
    {
        processSlaveLines(slaveId, socket);
    }
}

QString MasterReplicator::addSlave(QTcpSocket* socket)
{
    if (socket == NULL)
    {
        return "";
    }

    QString slaveId = generateSlaveId(socket);
    m_slaves.insert(slaveId, socket);
    m_recvBuffers.insert(slaveId, QByteArray());

    connect(socket, SIGNAL(disconnected()), this, SLOT(onSlaveDisconnected()));
    connect(socket, SIGNAL(readyRead()), this, SLOT(onSlaveMessage()));

    return slaveId;
}

void MasterReplicator::removeSlave(const QString& slaveId)
{
    if (m_slaves.contains(slaveId))
    {
        QTcpSocket* socket = m_slaves.value(slaveId);
        m_slaves.remove(slaveId);
        m_recvBuffers.remove(slaveId);
        if (socket != NULL)
        {
            socket->deleteLater();
        }
    }
}

QString MasterReplicator::generateSlaveId(QTcpSocket* socket) const
{
    Q_UNUSED(socket);
    return QString("slave_%1").arg(Utils::generateUniqueId());
}

void MasterReplicator::processSlaveLines(const QString& slaveId, QTcpSocket* socket)
{
    Q_UNUSED(slaveId);
    if (socket == NULL)
    {
        return;
    }

    QString sid;
    QHashIterator<QString, QTcpSocket*> it(m_slaves);
    while (it.hasNext())
    {
        it.next();
        if (it.value() == socket)
        {
            sid = it.key();
            break;
        }
    }
    if (sid.isEmpty())
    {
        return;
    }

    m_recvBuffers[sid].append(socket->readAll());
    QByteArray& buf = m_recvBuffers[sid];

    while (true)
    {
        int nl = buf.indexOf('\n');
        if (nl < 0)
        {
            break;
        }
        QString line = QString::fromUtf8(buf.left(nl));
        buf.remove(0, nl + 1);
        line = line.trimmed();
        if (line.isEmpty())
        {
            continue;
        }

        if (line == "PING" || line == "PING\n")
        {
            sendLine(socket, "PONG");
            continue;
        }

        ReplMessage msg;
        if (!ReplProtocol::parseLine(line, msg))
        {
            continue;
        }

        if (msg.type == REPL_MSG_CTRL && msg.ctrlCmd == "HELLO")
        {
            handleHello(sid, socket, msg.params);
        }
        else if (msg.type == REPL_MSG_CTRL && msg.ctrlCmd == "ACK")
        {
            if (!msg.params.isEmpty())
            {
                qint64 ackSeq = msg.params.at(0).toLongLong();
                ReplState::instance().setLastKnownMasterSeq(ackSeq);
            }
        }
    }
}

void MasterReplicator::handleHello(const QString& slaveId, QTcpSocket* socket,
                                   const QStringList& params)
{
    Q_UNUSED(slaveId);
    qint64 slaveLastSeq = 0;
    qint64 slaveEpoch = 0;
    if (params.size() >= 2)
    {
        slaveLastSeq = params.at(1).toLongLong();
    }
    if (params.size() >= 3)
    {
        slaveEpoch = params.at(2).toLongLong();
    }

    qint64 masterEpoch = ReplState::instance().epoch();
    if (slaveEpoch > masterEpoch)
    {
        LOG_WARN(QString("从库 epoch(%1) 高于主库(%2)，以主库 epoch 推送快照（从库将在 READY 后对齐）")
                 .arg(slaveEpoch).arg(masterEpoch));
    }

    int walSynced = currentWalSyncedCount();

    if (m_walManager == NULL)
    {
        sendLine(socket, ReplProtocol::encodeReady(ReplState::instance().nextSeq() - 1,
                                                   masterEpoch, walSynced));
        return;
    }

    QList<WalEntry> entries = m_walManager->readAllWalFiles();
    qint64 seq = 1;
    for (int i = 0; i < entries.size(); ++i)
    {
        if (seq > slaveLastSeq)
        {
            QString line = ReplProtocol::encodeRepl(seq, masterEpoch, entries.at(i));
            sendLine(socket, line);
        }
        ++seq;
    }

    ReplState::instance().setNextSeq(seq);
    ReplState::instance().save();
    sendLine(socket, ReplProtocol::encodeReady(seq - 1, masterEpoch, walSynced));
    LOG_INFO(QString("已向从库发送快照/增量: from_seq=%1, total=%2, wal_checkpoint=%3")
             .arg(slaveLastSeq + 1).arg(entries.size()).arg(walSynced));
}

void MasterReplicator::sendLine(QTcpSocket* socket, const QString& line)
{
    if (socket == NULL)
    {
        return;
    }
    QString payload = line;
    if (!payload.endsWith("\n"))
    {
        payload += "\n";
    }
    socket->write(payload.toUtf8());
}
