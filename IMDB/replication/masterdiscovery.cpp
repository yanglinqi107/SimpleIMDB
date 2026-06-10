/**
 * @file masterdiscovery.cpp
 */

#include "masterdiscovery.h"
#include "replication/replstate.h"
#include "common/logger.h"
#include <QNetworkInterface>
#include <QHostAddress>
#include <QStringList>
#include <unistd.h>

static bool isLoopbackIPv4(const QHostAddress& addr)
{
    if (addr.protocol() != QAbstractSocket::IPv4Protocol)
    {
        return false;
    }
    quint32 ip = addr.toIPv4Address();
    return (ip & 0xFF000000u) == 0x7F000000u;
}

static void sleepMs(int ms)
{
    if (ms > 0)
    {
        usleep(static_cast<useconds_t>(ms) * 1000u);
    }
}

static const char kMagic[] = "IMDB";

static bool parseDiscoveryLine(const QByteArray& data, QStringList& parts)
{
    QString line = QString::fromUtf8(data).trimmed();
    if (line.isEmpty())
    {
        return false;
    }
    parts = line.split('|');
    return parts.size() >= 2 && parts.at(0) == QLatin1String(kMagic);
}

static QString buildFindMasterRequest(const QString& nodeId)
{
    return QString("%1|FIND_MASTER|%2").arg(QLatin1String(kMagic)).arg(nodeId);
}

static QString buildMasterReply(const QString& masterIp,
                                int replicaPort,
                                int businessPort,
                                qint64 epoch,
                                const QString& nodeId)
{
    return QString("%1|MASTER|%2|%3|%4|%5|%6")
        .arg(QLatin1String(kMagic))
        .arg(masterIp)
        .arg(replicaPort)
        .arg(businessPort)
        .arg(epoch)
        .arg(nodeId);
}

bool MasterDiscovery::findMaster(QString& masterHost,
                                 int& masterBusinessPort,
                                 int replicaPort,
                                 int discoveryPort,
                                 int maxAttempts,
                                 int intervalMs,
                                 const QString& nodeId)
{
    masterHost.clear();

    if (maxAttempts < 1)
    {
        maxAttempts = 1;
    }
    if (intervalMs < 100)
    {
        intervalMs = 100;
    }

    QUdpSocket socket;
    if (!socket.bind(QHostAddress::Any, 0, QUdpSocket::ShareAddress))
    {
        LOG_ERROR(QString("主库发现: 绑定本地 UDP 失败: %1").arg(socket.errorString()));
        return false;
    }
    QByteArray request = buildFindMasterRequest(nodeId).toUtf8();
    QHostAddress broadcastAddr = QHostAddress::Broadcast;

    for (int attempt = 1; attempt <= maxAttempts; ++attempt)
    {
        LOG_INFO(QString("主库发现: 广播第 %1/%2 次 (UDP %3)")
                 .arg(attempt).arg(maxAttempts).arg(discoveryPort));

        qint64 sent = socket.writeDatagram(request, broadcastAddr,
                                           static_cast<quint16>(discoveryPort));
        if (sent < 0)
        {
            LOG_WARN(QString("主库发现: 发送广播失败: %1").arg(socket.errorString()));
        }

        if (socket.waitForReadyRead(intervalMs))
        {
            while (socket.hasPendingDatagrams())
            {
                QByteArray datagram;
                datagram.resize(socket.pendingDatagramSize());
                QHostAddress sender;
                quint16 senderPort = 0;
                socket.readDatagram(datagram.data(), datagram.size(),
                                    &sender, &senderPort);

                QStringList parts;
                if (!parseDiscoveryLine(datagram, parts))
                {
                    continue;
                }
                if (parts.size() < 6 || parts.at(1) != QLatin1String("MASTER"))
                {
                    continue;
                }

                QString host = parts.at(2).trimmed();
                bool okRepl = false;
                bool okBiz = false;
                int replPort = parts.at(3).toInt(&okRepl);
                int bizPort = parts.at(4).toInt(&okBiz);
                if (host.isEmpty() || !okRepl || !okBiz || replPort <= 0 || bizPort <= 0)
                {
                    continue;
                }
                if (replPort != replicaPort)
                {
                    LOG_WARN(QString("主库发现: 忽略复制端口不一致的应答 %1:%2")
                             .arg(host).arg(replPort));
                    continue;
                }

                masterHost = host;
                masterBusinessPort = bizPort;
                LOG_INFO(QString("主库发现: 收到主库应答 %1 (业务 %2, 复制 %3) 来自 %4")
                         .arg(host).arg(bizPort).arg(replPort).arg(sender.toString()));
                return true;
            }
        }

        if (attempt < maxAttempts)
        {
            sleepMs(intervalMs);
        }
    }

    LOG_WARN(QString("主库发现: 广播 %1 次未收到主库应答").arg(maxAttempts));
    return false;
}

MasterDiscoveryResponder::MasterDiscoveryResponder(QObject* parent)
    : QObject(parent)
    , m_socket(NULL)
    , m_replicaPort(3307)
    , m_businessPort(3306)
    , m_running(false)
{
}

MasterDiscoveryResponder::~MasterDiscoveryResponder()
{
    stop();
}

QString MasterDiscoveryResponder::pickLocalIPv4() const
{
    QList<QHostAddress> addrs = QNetworkInterface::allAddresses();
    for (int i = 0; i < addrs.size(); ++i)
    {
        const QHostAddress& addr = addrs.at(i);
        if (addr.protocol() == QAbstractSocket::IPv4Protocol
            && !isLoopbackIPv4(addr))
        {
            return addr.toString();
        }
    }
    return QString("127.0.0.1");
}

bool MasterDiscoveryResponder::start(int discoveryPort,
                                     int replicaPort,
                                     int businessPort,
                                     const QString& nodeId)
{
    stop();

    m_replicaPort = replicaPort;
    m_businessPort = businessPort;
    m_nodeId = nodeId;

    m_socket = new QUdpSocket(this);
    connect(m_socket, SIGNAL(readyRead()), this, SLOT(onReadyRead()));

    if (!m_socket->bind(static_cast<quint16>(discoveryPort),
                        QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint))
    {
        LOG_ERROR(QString("主库发现应答: 绑定 UDP %1 失败: %2")
                  .arg(discoveryPort).arg(m_socket->errorString()));
        delete m_socket;
        m_socket = NULL;
        return false;
    }

    m_running = true;
    LOG_INFO(QString("主库发现应答已启动: UDP %1, 本机 IP %2")
             .arg(discoveryPort).arg(pickLocalIPv4()));
    return true;
}

void MasterDiscoveryResponder::stop()
{
    if (m_socket != NULL)
    {
        m_socket->close();
        delete m_socket;
        m_socket = NULL;
    }
    m_running = false;
}

void MasterDiscoveryResponder::sendMasterReply(const QHostAddress& target, quint16 targetPort)
{
    if (m_socket == NULL)
    {
        return;
    }

    QString ip = pickLocalIPv4();
    qint64 epoch = ReplState::instance().epoch();
    QByteArray payload = buildMasterReply(ip, m_replicaPort, m_businessPort,
                                          epoch, m_nodeId).toUtf8();
    m_socket->writeDatagram(payload, target, targetPort);
}

void MasterDiscoveryResponder::onReadyRead()
{
    if (m_socket == NULL)
    {
        return;
    }

    while (m_socket->hasPendingDatagrams())
    {
        QByteArray datagram;
        datagram.resize(m_socket->pendingDatagramSize());
        QHostAddress sender;
        quint16 senderPort = 0;
        m_socket->readDatagram(datagram.data(), datagram.size(),
                               &sender, &senderPort);

        QStringList parts;
        if (!parseDiscoveryLine(datagram, parts))
        {
            continue;
        }
        if (parts.size() < 3 || parts.at(1) != QLatin1String("FIND_MASTER"))
        {
            continue;
        }

        QString seekerId = parts.at(2);
        LOG_INFO(QString("主库发现应答: 收到寻主广播 from %1 (node=%2)")
                 .arg(sender.toString()).arg(seekerId));
        sendMasterReply(sender, senderPort);
    }
}
