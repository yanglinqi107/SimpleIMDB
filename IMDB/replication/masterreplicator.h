/**
 * @file masterreplicator.h
 * @brief 主节点复制器头文件
 */

#ifndef MASTERREPLICATOR_H
#define MASTERREPLICATOR_H

#include "replication/replicator.h"
#include <QTcpServer>
#include <QHash>
#include <QByteArray>

class WalManager;
class WalEntry;
class WalSyncer;
class MasterDiscoveryResponder;

class MasterReplicator : public Replicator
{
    Q_OBJECT

public:
    explicit MasterReplicator(QObject* parent = NULL);
    ~MasterReplicator();

    bool start(int port = 3307);
    bool start();
    void stop();

    QString getRole() const;
    QString getPeerAddress() const;
    quint16 getPeerPort() const;

    bool setWalManager(WalManager* manager);
    void setWalSyncer(WalSyncer* syncer);
    int syncWalEntry(qint64 seq, qint64 epoch, const WalEntry& entry);
    int syncData(const QString& data);

    int getSlaveCount() const;
    QStringList getSlaveList() const;

public slots:
    void onWalEntryCommitted(const WalEntry& entry, qint64 seq);
    void onWalCheckpointUpdated(int syncedCount);

signals:
    void slaveConnected(const QString& slaveId);
    void slaveDisconnected(const QString& slaveId);

private slots:
    void onNewConnection();
    void onSlaveDisconnected();
    void onSlaveMessage();

private:
    QString addSlave(QTcpSocket* socket);
    void removeSlave(const QString& slaveId);
    QString generateSlaveId(QTcpSocket* socket) const;
    void processSlaveLines(const QString& slaveId, QTcpSocket* socket);
    void handleHello(const QString& slaveId, QTcpSocket* socket, const QStringList& params);
    void sendLine(QTcpSocket* socket, const QString& line);
    void broadcastCheckpoint(int syncedCount);
    int currentWalSyncedCount() const;

private:
    QTcpServer*                  m_server;
    QHash<QString, QTcpSocket*>  m_slaves;
    QHash<QString, QByteArray>   m_recvBuffers;
    WalManager*                  m_walManager;
    WalSyncer*                   m_walSyncer;
    MasterDiscoveryResponder*    m_discoveryResponder;
};

#endif // MASTERREPLICATOR_H
