/**
 * @file tcpsocket.h
 * @brief TCP Socket封装头文件
 * @author Alex (Engineer)
 * @date 2024
 */

#ifndef TCPSOCKET_H
#define TCPSOCKET_H

#include <QObject>
#include <QTcpSocket>
#include <QAbstractSocket>
#include <QHash>

/**
 * @brief TCP Socket封装类
 * 
 * 封装QTcpSocket，提供以下功能：
 * - 自动重连
 * - 消息分帧（基于换行符）
 * - 信号封装
 * - 错误处理
 */
class TcpSocket : public QObject
{
    Q_OBJECT

public:
    /**
     * @brief 构造函数（服务器端使用）
     * @param tcpSocket QTcpSocket指针
     * @param parent 父对象
     */
    explicit TcpSocket(QTcpSocket* tcpSocket, QObject* parent = NULL);

    /**
     * @brief 构造函数（客户端使用）
     * @param host 主机地址
     * @param port 端口号
     * @param parent 父对象
     */
    TcpSocket(const QString& host, quint16 port, QObject* parent = NULL);

    /**
     * @brief 析构函数
     */
    ~TcpSocket();

    /**
     * @brief 获取Socket ID
     * @return Socket描述符
     */
    int getSocketId() const;

    /**
     * @brief 获取对端地址
     * @return 对端地址字符串
     */
    QString getPeerAddress() const;

    /**
     * @brief 获取对端端口
     * @return 对端端口号
     */
    quint16 getPeerPort() const;

    /**
     * @brief 发送消息
     * @param message 消息内容
     * @return 是否发送成功
     */
    bool sendMessage(const QString& message);

    /**
     * @brief 关闭连接
     */
    void close();

    /**
     * @brief 检查连接是否打开
     * @return 是否打开
     */
    bool isOpen() const;

    /**
     * @brief 获取底层QTcpSocket
     * @return QTcpSocket指针
     */
    QTcpSocket* getTcpSocket() const;

    /**
     * @brief 标记为故障探测/心跳短连接（仅 PING，降低断开日志级别）
     */
    void setHealthProbe(bool healthProbe);

    bool isHealthProbe() const;

    void setBusinessLogged(bool logged);
    bool isBusinessLogged() const;

signals:
    /**
     * @brief 连接断开信号
     * @param socketId Socket ID
     */
    void disconnected(int socketId);

    /**
     * @brief 消息就绪信号
     * @param socketId Socket ID
     * @param message 消息内容
     */
    void messageReady(int socketId, const QString& message);

    /**
     * @brief 错误发生信号
     * @param socketId Socket ID
     * @param error 错误描述
     */
    void errorOccurred(int socketId, const QString& error);

private slots:
    /**
     * @brief 处理数据可读
     */
    void onReadyRead();

    /**
     * @brief 处理连接断开
     */
    void onDisconnected();

    /**
     * @brief 处理错误
     * @param error Socket错误
     */
    void onError(QAbstractSocket::SocketError error);

private:
    /**
     * @brief 初始化连接信号
     */
    void initConnections();

    /**
     * @brief 处理接收到的数据
     */
    void processData();

private:
    QTcpSocket*   m_tcpSocket;   ///< 底层QTcpSocket
    int        m_socketId;    ///< Socket描述符
    QByteArray     m_buffer;      ///< 接收缓冲区
    bool           m_healthProbe;   ///< 是否为 PING 健康探测连接
    bool           m_businessLogged; ///< 是否已记录业务连接 INFO 日志
};

#endif // TCPSOCKET_H
