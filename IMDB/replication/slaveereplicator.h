/**
 * @file slaveereplicator.h
 * @brief 从节点复制器头文件
 */

#ifndef SLAVEEREPLICATOR_H
#define SLAVEEREPLICATOR_H

#include "replication/replicator.h"
#include "replication/replprotocol.h"

class SqlExecutor;
class WalWriter;
class WalManager;

class SlaveReplicator : public Replicator
{
    Q_OBJECT

public:
    explicit SlaveReplicator(QObject* parent = NULL);
    ~SlaveReplicator();

    bool start(const QString& masterHost = "localhost", quint16 masterPort = 3307);
    bool start();
    void stop();

    QString getRole() const;
    QString getPeerAddress() const;
    quint16 getPeerPort() const;

    bool isConnected() const;
    bool reconnect();

    void setSqlExecutor(SqlExecutor* executor);
    void setWalWriter(WalWriter* writer);
    void setWalManager(WalManager* manager);
    void setCheckpointFile(const QString& path);

signals:
    void masterConnected();
    void masterDisconnected();
    void dataSynced(const QString& data);
    void walEntryApplied(qint64 seq);

private slots:
    void onConnected();
    void onDisconnected();
    void onReadyRead();
    void onError(QAbstractSocket::SocketError error);
    void onReconnectTimeout();

private:
    void startReconnectTimer();
    void stopReconnectTimer();
    void sendHello();
    void processLines();
    void handleReplMessage(const ReplMessage& msg);
    void handleCheckpoint(const ReplMessage& msg);
    void applyWalCheckpoint(int masterCount, qint64 epoch);
    void sendAck(qint64 seq);

private:
    QString         m_masterHost;
    quint16         m_masterPort;
    QTimer*         m_reconnectTimer;
    int             m_reconnectInterval;
    int             m_reconnectCount;
    QByteArray      m_recvBuffer;
    SqlExecutor*    m_executor;
    WalWriter*      m_walWriter;
    WalManager*     m_walManager;
    QString         m_checkpointFile;
    bool            m_snapshotReady;
};

#endif // SLAVEEREPLICATOR_H
