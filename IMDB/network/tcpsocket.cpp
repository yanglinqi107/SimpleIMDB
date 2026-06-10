/**
 * @file tcpsocket.cpp
 * @brief TCP Socket封装实现
 * @author Alex (Engineer)
 * @date 2024
 */

#include "tcpsocket.h"
#include "common/logger.h"
#include <QHostAddress>

/**
 * @brief 构造函数（服务器端使用）
 * @param tcpSocket QTcpSocket指针
 * @param parent 父对象
 */
TcpSocket::TcpSocket(QTcpSocket* tcpSocket, QObject* parent)
    : QObject(parent)
    , m_tcpSocket(tcpSocket)
    , m_socketId(-1)
    , m_healthProbe(false)
    , m_businessLogged(false)
{
    if (m_tcpSocket != NULL)
    {
        m_socketId = m_tcpSocket->socketDescriptor();
    }
    
    initConnections();
    LOG_DEBUG(QString("TcpSocket 创建（服务器）: socketId=%1").arg(m_socketId));
}

/**
 * @brief 构造函数（客户端使用）
 * @param host 主机地址
 * @param port 端口号
 * @param parent 父对象
 */
TcpSocket::TcpSocket(const QString& host, quint16 port, QObject* parent)
    : QObject(parent)
    , m_tcpSocket(new QTcpSocket(this))
    , m_socketId(-1)
    , m_healthProbe(false)
    , m_businessLogged(false)
{
    initConnections();
    
    // 连接到服务器
    m_tcpSocket->connectToHost(host, port);
    
    LOG_DEBUG(QString("TcpSocket 创建（客户端）: %1:%2").arg(host).arg(port));
}

/**
 * @brief 析构函数
 */
TcpSocket::~TcpSocket()
{
    close();
    LOG_DEBUG(QString("TcpSocket 销毁: socketId=%1").arg(m_socketId));
}

/**
 * @brief 获取Socket ID
 * @return Socket描述符
 */
int TcpSocket::getSocketId() const
{
    return m_socketId;
}

/**
 * @brief 获取对端地址
 * @return 对端地址字符串
 */
QString TcpSocket::getPeerAddress() const
{
    if (m_tcpSocket == NULL)
    {
        return QString();
    }
    return m_tcpSocket->peerAddress().toString();
}

/**
 * @brief 获取对端端口
 * @return 对端端口号
 */
quint16 TcpSocket::getPeerPort() const
{
    if (m_tcpSocket == NULL)
    {
        return 0;
    }
    return m_tcpSocket->peerPort();
}

/**
 * @brief 发送消息
 * @param message 消息内容
 * @return 是否发送成功
 */
bool TcpSocket::sendMessage(const QString& message)
{
    if (m_tcpSocket == NULL || !m_tcpSocket->isOpen())
    {
        LOG_ERROR(QString("Socket未打开: socketId=%1").arg(m_socketId));
        return false;
    }
    
    // 添加换行符作为消息分隔符
    QByteArray data = message.toUtf8() + "\n";
    qint64 bytesWritten = m_tcpSocket->write(data);
    
    if (bytesWritten == -1)
    {
        LOG_ERROR(QString("发送消息失败: socketId=%1, error=%2")
                  .arg(m_socketId).arg(m_tcpSocket->errorString()));
        return false;
    }
    
    LOG_DEBUG(QString("发送消息: socketId=%1, bytes=%2, message=%3")
              .arg(m_socketId).arg(bytesWritten).arg(message));
    
    return true;
}

/**
 * @brief 关闭连接
 */
void TcpSocket::close()
{
    if (m_tcpSocket != NULL)
    {
        m_tcpSocket->disconnectFromHost();
        if (m_tcpSocket->state() != QAbstractSocket::UnconnectedState)
        {
            m_tcpSocket->waitForDisconnected(3000);
        }
    }
}

/**
 * @brief 检查连接是否打开
 * @return 是否打开
 */
bool TcpSocket::isOpen() const
{
    if (m_tcpSocket == NULL)
    {
        return false;
    }
    return m_tcpSocket->isOpen() && 
           m_tcpSocket->state() == QAbstractSocket::ConnectedState;
}

/**
 * @brief 获取底层QTcpSocket
 * @return QTcpSocket指针
 */
QTcpSocket* TcpSocket::getTcpSocket() const
{
    return m_tcpSocket;
}

/**
 * @brief 初始化连接信号
 */
void TcpSocket::initConnections()
{
    if (m_tcpSocket == NULL)
    {
        return;
    }
    
    connect(m_tcpSocket, SIGNAL(readyRead()),
            this, SLOT(onReadyRead()));
    connect(m_tcpSocket, SIGNAL(disconnected()),
            this, SLOT(onDisconnected()));
    connect(m_tcpSocket, SIGNAL(error(QAbstractSocket::SocketError)),
            this, SLOT(onError(QAbstractSocket::SocketError)));
}

/**
 * @brief 处理数据可读
 */
void TcpSocket::onReadyRead()
{
    if (m_tcpSocket == NULL)
    {
        return;
    }
    
    // 读取所有可用数据
    QByteArray data = m_tcpSocket->readAll();
    m_buffer.append(data);
    
    LOG_DEBUG(QString("接收到数据: socketId=%1, bytes=%2")
              .arg(m_socketId).arg(data.size()));
    
    // 处理数据（按行分割）
    processData();
}

/**
 * @brief 处理连接断开
 */
void TcpSocket::setHealthProbe(bool healthProbe)
{
    m_healthProbe = healthProbe;
}

bool TcpSocket::isHealthProbe() const
{
    return m_healthProbe;
}

void TcpSocket::setBusinessLogged(bool logged)
{
    m_businessLogged = logged;
}

bool TcpSocket::isBusinessLogged() const
{
    return m_businessLogged;
}

void TcpSocket::onDisconnected()
{
    if (m_healthProbe)
    {
        LOG_DEBUG(QString("健康探测连接关闭: socketId=%1").arg(m_socketId));
    }
    else
    {
        LOG_INFO(QString("Socket断开连接: socketId=%1").arg(m_socketId));
    }
    emit disconnected(m_socketId);
}

/**
 * @brief 处理错误
 * @param error Socket错误
 */
void TcpSocket::onError(QAbstractSocket::SocketError error)
{
    QString errorMsg = m_tcpSocket != NULL ? m_tcpSocket->errorString() : QString("unknown");

    if (m_healthProbe)
    {
        LOG_DEBUG(QString("健康探测连接结束: socketId=%1").arg(m_socketId));
        return;
    }

    if (error == QAbstractSocket::RemoteHostClosedError)
    {
        LOG_DEBUG(QString("客户端关闭连接: socketId=%1").arg(m_socketId));
        return;
    }

    LOG_ERROR(QString("Socket错误: socketId=%1, error=%2")
              .arg(m_socketId).arg(errorMsg));
    emit errorOccurred(m_socketId, errorMsg);
}

/**
 * @brief 处理接收到的数据
 */
void TcpSocket::processData()
{
    // 按换行符分割消息
    while (true)
    {
        int pos = m_buffer.indexOf('\n');
        if (pos == -1)
        {
            break;  // 没有完整消息
        }
        
        // 提取一条完整消息
        QByteArray line = m_buffer.left(pos);
        m_buffer.remove(0, pos + 1);
        
        QString message = QString::fromUtf8(line);
        
        LOG_DEBUG(QString("消息就绪: socketId=%1, message=%2")
                  .arg(m_socketId).arg(message));
        
        // 发射消息就绪信号
        emit messageReady(m_socketId, message);
    }
}
