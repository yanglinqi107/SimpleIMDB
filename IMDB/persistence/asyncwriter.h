/**
 * @file asyncwriter.h
 * @brief 异步持久化写入线程头文件
 * @author Alex (Engineer)
 * @date 2024
 */

#ifndef ASYNCWRITER_H
#define ASYNCWRITER_H

#include <QObject>
#include <QThread>
#include <QMutex>
#include <QWaitCondition>
#include <QQueue>
#include <QList>
#include <QString>
#include "persistence/writeoperation.h"
#include "persistence/dbconnector.h"

/**
 * @brief 异步持久化写入线程类
 * 
 * 异步将写操作持久化到磁盘数据库，支持：
 * - 异步批量写入
 * - 写入间隔控制
 * - 队列满时阻塞
 * - 线程安全
 */
class AsyncWriter : public QThread
{
    Q_OBJECT

public:
    /**
     * @brief 构造函数
     * @param parent 父对象
     */
    explicit AsyncWriter(QObject* parent = NULL);

    /**
     * @brief 析构函数
     */
    ~AsyncWriter();

    /**
     * @brief 设置数据库连接
     * @param connector DbConnector指针
     */
    void setDbConnector(DbConnector* connector);

    /**
     * @brief 添加写操作到队列
     * @param op 写操作
     * @return 是否添加成功
     */
    bool enqueueOperation(const WriteOperation& op);

    /**
     * @brief 获取队列大小
     * @return 队列中的操作数
     */
    int getQueueSize() const;

    /**
     * @brief 设置写入间隔
     * @param intervalMs 间隔（毫秒）
     */
    void setWriteInterval(int intervalMs);

    /**
     * @brief 获取写入间隔
     * @return 间隔（毫秒）
     */
    int getWriteInterval() const;

    /**
     * @brief 停止写入线程
     */
    void stop();

signals:
    /**
     * @brief 写入完成信号
     * @param count 写入的操作数
     */
    void writeCompleted(int count);

    /**
     * @brief 写入错误信号
     * @param errorMsg 错误消息
     */
    void writeError(const QString& errorMsg);

protected:
    /**
     * @brief 线程运行函数（重写QThread的虚函数）
     */
    void run();

private:
    /**
     * @brief 写入一批操作
     * @param operations 操作列表
     * @return 是否全部写入成功
     */
    bool writeBatch(const QList<WriteOperation>& operations);

    /**
     * @brief 执行单个写操作
     * @param op 写操作
     * @return 是否执行成功
     */
    bool executeOperation(const WriteOperation& op);

private:
    DbConnector*            m_connector;    ///< 数据库连接指针
    QQueue<WriteOperation>  m_queue;        ///< 写入队列
    mutable QMutex          m_mutex;        ///< 互斥锁
    QWaitCondition         m_condition;    ///< 条件变量
    bool                    m_stopped;      ///< 停止标志
    int                     m_writeInterval; ///< 写入间隔（毫秒）
    int                     m_maxBatchSize; ///< 最大批量大小

    // 禁用拷贝
    AsyncWriter(const AsyncWriter&);
    AsyncWriter& operator=(const AsyncWriter&);
};

#endif // ASYNCWRITER_H
