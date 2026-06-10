/**
 * @file replicator.h
 * @brief 复制器基类头文件
 * @author Alex (Engineer)
 * @date 2024
 */

#ifndef REPLICATOR_H
#define REPLICATOR_H

#include <QObject>
#include <QString>
#include <QTcpSocket>
#include <QTcpServer>
#include <QTimer>

/**
 * @brief 复制器基类
 * 
 * 定义主从复制的通用接口，包括：
 * - 启动/停止复制
 * - 发送/接收数据
 * - 心跳检测
 * - 错误处理
 */
class Replicator : public QObject
{
    Q_OBJECT

public:
    /**
     * @brief 构造函数
     * @param parent 父对象
     */
    explicit Replicator(QObject* parent = NULL);

    /**
     * @brief 析构函数
     */
    virtual ~Replicator();

    /**
     * @brief 启动复制
     * @return 是否启动成功
     */
    virtual bool start() = 0;

    /**
     * @brief 停止复制
     */
    virtual void stop() = 0;

    /**
     * @brief 检查复制是否运行中
     * @return 是否运行中
     */
    bool isRunning() const;

    /**
     * @brief 获取角色名称
     * @return 角色名称（"master" 或 "slave"）
     */
    virtual QString getRole() const = 0;

    /**
     * @brief 获取对端地址
     * @return 地址字符串
     */
    virtual QString getPeerAddress() const = 0;

    /**
     * @brief 获取对端端口
     * @return 端口号
     */
    virtual quint16 getPeerPort() const = 0;

    /**
     * @brief 发送数据
     * @param data 数据字符串
     * @return 是否发送成功
     */
    virtual bool sendData(const QString& data);

    /**
     * @brief 接收数据
     * @param data [输出] 数据字符串
     * @return 是否接收成功
     */
    virtual bool receiveData(QString& data);

signals:
    /**
     * @brief 数据接收信号
     * @param data 数据字符串
     */
    void dataReceived(const QString& data);

    /**
     * @brief 错误发生信号
     * @param errorMsg 错误消息
     */
    void errorOccurred(const QString& errorMsg);

    /**
     * @brief 连接断开信号
     */
    void disconnected();

protected:
    /**
     * @brief 设置运行状态
     * @param running 是否运行中
     */
    void setRunning(bool running);

    /**
     * @brief 启动心跳检测
     * @param intervalMs 心跳间隔（毫秒）
     */
    void startHeartbeat(int intervalMs = 5000);

    /**
     * @brief 停止心跳检测
     */
    void stopHeartbeat();

    /**
     * @brief 发送心跳
     */
    virtual void sendHeartbeat();

    /**
     * @brief 处理心跳响应
     */
    virtual void handleHeartbeat();

protected slots:
    /**
     * @brief 心跳定时器超时
     */
    void onHeartbeatTimeout();

    /**
     * @brief 连接断开
     */
    virtual void onDisconnected();

    /**
     * @brief 数据可读
     */
    virtual void onReadyRead();

protected:
    bool        m_running;      ///< 是否运行中
    QTcpSocket* m_socket;       ///< TCP Socket
    QTimer*     m_heartbeatTimer; ///< 心跳定时器
    qint64      m_lastHeartbeat; ///< 最后一次心跳时间
};

#endif // REPLICATOR_H
