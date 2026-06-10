/**
 * @file tcpserver.cpp
 * @brief TCP服务器封装实现
 * @author Alex (Engineer)
 * @date 2024
 */

#include "tcpserver.h"
#include "common/logger.h"

/**
 * @brief 构造函数
 * @param parent 父对象
 */
TcpServer::TcpServer(QObject* parent)
    : QTcpServer(parent)
{
    LOG_DEBUG("TcpServer 创建");
}

/**
 * @brief 析构函数
 */
TcpServer::~TcpServer()
{
    closeAllConnections();
    LOG_DEBUG("TcpServer 销毁");
}

/**
 * @brief 处理新的连接
 * @param socketId Socket描述符
 */
void TcpServer::incomingConnection(int socketId)
{
    LOG_DEBUG(QString("新的客户端连接: socketId=%1").arg(socketId));
    
    // 创建新的TcpSocket
    QTcpSocket* tcpSocket = new QTcpSocket(this);
    
    if (!tcpSocket->setSocketDescriptor(socketId))
    {
        LOG_ERROR(QString("设置Socket描述符失败: %1").arg(tcpSocket->errorString()));
        delete tcpSocket;
        return;
    }
    
    // 创建TcpSocket封装
    TcpSocket* socketWrapper = new TcpSocket(tcpSocket, this);
    
    // 添加到连接列表
    addConnection(socketWrapper);
    
    // 连接信号
    connect(socketWrapper, SIGNAL(disconnected(int)), 
            this, SLOT(onClientDisconnected(int)));
    connect(socketWrapper, SIGNAL(messageReady(int, const QString&)),
            this, SLOT(onClientMessage(int, const QString&)));
    
    // 发射客户端连接信号
    emit clientConnected(socketId);
    
    LOG_DEBUG(QString("客户端连接成功: socketId=%1, 当前连接数=%2")
             .arg(socketId).arg(getConnectionCount()));
}

/**
 * @brief 获取客户端连接数
 * @return 连接数
 */
int TcpServer::getConnectionCount() const
{
    return m_connections.size();
}

/**
 * @brief 获取指定客户端连接
 * @param socketId Socket ID
 * @return TcpSocket指针
 */
TcpSocket* TcpServer::getConnection(int socketId) const
{
    if (m_connections.contains(socketId))
    {
        return m_connections.value(socketId);
    }
    return NULL;
}

/**
 * @brief 广播消息给所有客户端
 * @param message 消息内容
 */
void TcpServer::broadcastMessage(const QString& message)
{
    QHashIterator<int, TcpSocket*> it(m_connections);
    while (it.hasNext())
    {
        it.next();
        TcpSocket* socket = it.value();
        if (socket != NULL)
        {
            socket->sendMessage(message);
        }
    }
    
    LOG_DEBUG(QString("广播消息给 %1 个客户端: %2")
              .arg(m_connections.size()).arg(message));
}

/**
 * @brief 关闭所有客户端连接
 */
void TcpServer::closeAllConnections()
{
    QHashIterator<int, TcpSocket*> it(m_connections);
    while (it.hasNext())
    {
        it.next();
        TcpSocket* socket = it.value();
        if (socket != NULL)
        {
            socket->close();
            delete socket;
        }
    }
    
    m_connections.clear();
    LOG_INFO("已关闭所有客户端连接");
}

/**
 * @brief 处理客户端断开连接
 * @param socketId Socket ID
 */
void TcpServer::onClientDisconnected(int socketId)
{
    TcpSocket* socket = getConnection(socketId);
    if (socket != NULL && socket->isHealthProbe())
    {
        LOG_DEBUG(QString("健康探测客户端断开: socketId=%1").arg(socketId));
    }
    else
    {
        LOG_INFO(QString("客户端断开连接: socketId=%1").arg(socketId));
    }

    removeConnection(socketId);
    emit clientDisconnected(socketId);
}

/**
 * @brief 处理客户端消息
 * @param socketId Socket ID
 * @param message 消息内容
 */
void TcpServer::onClientMessage(int socketId, const QString& message)
{
    LOG_DEBUG(QString("接收到消息: socketId=%1, message=%2")
              .arg(socketId).arg(message));
    
    emit messageReceived(socketId, message);
}

/**
 * @brief 添加客户端连接
 * @param socket TcpSocket指针
 */
void TcpServer::addConnection(TcpSocket* socket)
{
    if (socket == NULL)
    {
        return;
    }
    
    int socketId = socket->getSocketId();
    m_connections.insert(socketId, socket);
}

/**
 * @brief 移除客户端连接
 * @param socketId Socket ID
 */
void TcpServer::removeConnection(int socketId)
{
    if (m_connections.contains(socketId))
    {
        TcpSocket* socket = m_connections.value(socketId);
        m_connections.remove(socketId);
        
        if (socket != NULL)
        {
            socket->deleteLater();
        }
    }
}
