/**
 * @file replicator.cpp
 * @brief 复制器基类实现
 * @author Alex (Engineer)
 * @date 2024
 */

#include "replicator.h"
#include "common/logger.h"

/**
 * @brief 构造函数
 */
Replicator::Replicator(QObject* parent)
    : QObject(parent)
    , m_running(false)
    , m_socket(NULL)
    , m_heartbeatTimer(NULL)
    , m_lastHeartbeat(0)
{
    LOG_DEBUG("Replicator 创建");
}

/**
 * @brief 析构函数
 */
Replicator::~Replicator()
{
    // 注意：不能在此调用纯虚函数 stop()
    // 子类析构函数中应自行负责资源清理
    setRunning(false);
    stopHeartbeat();
    LOG_DEBUG("Replicator 销毁");
}

/**
 * @brief 检查复制是否运行中
 */
bool Replicator::isRunning() const
{
    return m_running;
}

/**
 * @brief 发送数据
 */
bool Replicator::sendData(const QString& data)
{
    if (m_socket == NULL || !m_socket->isOpen())
    {
        LOG_DEBUG("复制通道无可用 Socket，跳过发送");
        return false;
    }
    
    // 添加换行符作为消息分隔符
    QByteArray buffer = data.toUtf8() + "\n";
    qint64 bytesWritten = m_socket->write(buffer);
    
    if (bytesWritten == -1)
    {
        LOG_ERROR(QString("发送数据失败: %1").arg(m_socket->errorString()));
        return false;
    }
    
    LOG_DEBUG(QString("发送数据: %1 bytes").arg(bytesWritten));
    return true;
}

/**
 * @brief 接收数据
 */
bool Replicator::receiveData(QString& data)
{
    if (m_socket == NULL || !m_socket->isOpen())
    {
        return false;
    }
    
    // 读取所有可用数据
    QByteArray buffer = m_socket->readAll();
    
    if (buffer.isEmpty())
    {
        return false;
    }
    
    data = QString::fromUtf8(buffer);
    
    LOG_DEBUG(QString("接收数据: %1 bytes").arg(buffer.size()));
    return true;
}

/**
 * @brief 设置运行状态
 */
void Replicator::setRunning(bool running)
{
    m_running = running;
}

/**
 * @brief 启动心跳检测
 */
void Replicator::startHeartbeat(int intervalMs)
{
    if (m_heartbeatTimer == NULL)
    {
        m_heartbeatTimer = new QTimer(this);
        connect(m_heartbeatTimer, SIGNAL(timeout()), 
                this, SLOT(onHeartbeatTimeout()));
    }
    
    m_heartbeatTimer->start(intervalMs);
    m_lastHeartbeat = QDateTime::currentMSecsSinceEpoch();
    
    LOG_DEBUG(QString("心跳检测启动，间隔: %1ms").arg(intervalMs));
}

/**
 * @brief 停止心跳检测
 */
void Replicator::stopHeartbeat()
{
    if (m_heartbeatTimer != NULL)
    {
        m_heartbeatTimer->stop();
        LOG_DEBUG("心跳检测停止");
    }
}

/**
 * @brief 发送心跳
 */
void Replicator::sendHeartbeat()
{
    if (!m_running)
    {
        return;
    }
    
    QString heartbeat = "PING\n";
    if (sendData(heartbeat))
    {
        m_lastHeartbeat = QDateTime::currentMSecsSinceEpoch();
        LOG_DEBUG("发送心跳");
    }
}

/**
 * @brief 处理心跳响应
 */
void Replicator::handleHeartbeat()
{
    m_lastHeartbeat = QDateTime::currentMSecsSinceEpoch();
    LOG_DEBUG("收到心跳响应");
}

/**
 * @brief 心跳定时器超时
 */
void Replicator::onHeartbeatTimeout()
{
    if (!m_running)
    {
        return;
    }
    
    // 检查心跳超时
    qint64 now = QDateTime::currentMSecsSinceEpoch();
    qint64 timeout = 15000;  // 15秒超时
    
    if (now - m_lastHeartbeat > timeout)
    {
        LOG_WARN("心跳超时");
        emit errorOccurred("Heartbeat timeout");
        onDisconnected();
    }
    
    // 发送心跳
    sendHeartbeat();
}

/**
 * @brief 连接断开
 */
void Replicator::onDisconnected()
{
    LOG_WARN("复制连接断开");
    m_running = false;
    emit disconnected();
}

/**
 * @brief 数据可读
 */
void Replicator::onReadyRead()
{
    if (m_socket == NULL)
    {
        return;
    }
    
    // 读取数据
    QString data;
    if (receiveData(data))
    {
        // 处理PING/PONG
        if (data.trimmed() == "PING")
        {
            // 响应PONG
            sendData("PONG\n");
            return;
        }
        else if (data.trimmed() == "PONG")
        {
            // 心跳响应
            handleHeartbeat();
            return;
        }
        
        // 发射数据接收信号
        emit dataReceived(data);
    }
}
