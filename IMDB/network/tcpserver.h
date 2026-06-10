/**
 * @file tcpserver.h
 * @brief TCP服务器封装头文件
 * @author Alex (Engineer)
 * @date 2024
 */

#ifndef TCPSERVER_H
#define TCPSERVER_H

#include <QObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <QHash>
#include "network/tcpsocket.h"

/**
 * @brief TCP服务器类
 * 
 * 封装QTcpServer，提供以下功能：
 * - 监听指定地址和端口
 * - 接受客户端连接
 * - 管理客户端连接列表
 * - 广播消息给所有客户端
 */
class TcpServer : public QTcpServer
{
    Q_OBJECT

public:
    /**
     * @brief 构造函数
     * @param parent 父对象
     */
    explicit TcpServer(QObject* parent = NULL);

    /**
     * @brief 析构函数
     */
    ~TcpServer();

    /**
     * @brief 获取客户端连接数
     * @return 连接数
     */
    int getConnectionCount() const;

    /**
     * @brief 获取指定客户端连接
     * @param socketId Socket ID
     * @return TcpSocket指针，如果不存在返回NULL
     */
    TcpSocket* getConnection(int socketId) const;

    /**
     * @brief 广播消息给所有客户端
     * @param message 消息内容
     */
    void broadcastMessage(const QString& message);

    /**
     * @brief 关闭所有客户端连接
     */
    void closeAllConnections();

signals:
    /**
     * @brief 客户端连接信号
     * @param socketId Socket ID
     */
    void clientConnected(int socketId);

    /**
     * @brief 客户端断开连接信号
     * @param socketId Socket ID
     */
    void clientDisconnected(int socketId);

    /**
     * @brief 接收到消息信号
     * @param socketId Socket ID
     * @param message 消息内容
     */
    void messageReceived(int socketId, const QString& message);

protected:
    /**
     * @brief 处理新的连接（重写QTcpServer的虚函数）
     * @param socketId Socket描述符
     */
    void incomingConnection(int socketId);

private slots:
    /**
     * @brief 处理客户端断开连接
     * @param socketId Socket ID
     */
    void onClientDisconnected(int socketId);

    /**
     * @brief 处理客户端消息
     * @param socketId Socket ID
     * @param message 消息内容
     */
    void onClientMessage(int socketId, const QString& message);

private:
    /**
     * @brief 添加客户端连接
     * @param socket TcpSocket指针
     */
    void addConnection(TcpSocket* socket);

    /**
     * @brief 移除客户端连接
     * @param socketId Socket ID
     */
    void removeConnection(int socketId);

private:
    QHash<int, TcpSocket*> m_connections;  ///< 客户端连接哈希表
};

#endif // TCPSERVER_H
