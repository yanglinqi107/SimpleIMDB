/**
 * @file masterdiscovery.h
 * @brief 主库 UDP 广播发现（从库寻主 / 主库应答）
 */

#ifndef MASTERDISCOVERY_H
#define MASTERDISCOVERY_H

#include <QObject>
#include <QString>
#include <QUdpSocket>

/**
 * @brief 从库启动时通过广播查找主库
 */
class MasterDiscovery
{
public:
    static bool findMaster(QString& masterHost,
                           int& masterBusinessPort,
                           int replicaPort,
                           int discoveryPort,
                           int maxAttempts,
                           int intervalMs,
                           const QString& nodeId);
};

/**
 * @brief 主库/standalone 不启动；主库模式下应答 FIND_MASTER 广播
 */
class MasterDiscoveryResponder : public QObject
{
    Q_OBJECT

public:
    explicit MasterDiscoveryResponder(QObject* parent = NULL);
    ~MasterDiscoveryResponder();

    bool start(int discoveryPort,
               int replicaPort,
               int businessPort,
               const QString& nodeId);
    void stop();

private slots:
    void onReadyRead();

private:
    QString pickLocalIPv4() const;
    void sendMasterReply(const QHostAddress& target, quint16 targetPort);

private:
    QUdpSocket* m_socket;
    int         m_replicaPort;
    int         m_businessPort;
    QString     m_nodeId;
    bool        m_running;
};

#endif // MASTERDISCOVERY_H
