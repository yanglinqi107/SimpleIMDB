/**
 * @file walwriter.h
 * @brief WAL写入线程头文件
 * @author Alex (Engineer)
 * @date 2024
 */

#ifndef WALWRITER_H
#define WALWRITER_H

#include <QObject>
#include <QThread>
#include <QMutex>
#include <QWaitCondition>
#include <QQueue>
#include "wal/walentry.h"

class WalManager;  // 前向声明

/**
 * @brief WAL写入线程类
 * 
 * 异步写入WAL条目，支持：
 * - 异步批量写入
 * - 刷盘间隔控制
 * - 队列满时阻塞
 * - 线程安全
 */
class WalWriter : public QThread
{
    Q_OBJECT

public:
    /**
     * @brief 构造函数
     * @param parent 父对象
     */
    explicit WalWriter(QObject* parent = NULL);

    /**
     * @brief 析构函数
     */
    ~WalWriter();

    /**
     * @brief 设置WAL管理器
     * @param manager WalManager指针
     */
    void setWalManager(WalManager* manager);

    /**
     * @brief 添加WAL条目到写入队列
     * @param entry WAL条目
     * @return 是否添加成功
     */
    bool enqueueEntry(const WalEntry& entry);

    /**
     * @brief 获取队列大小
     * @return 队列中的条目数
     */
    int getQueueSize() const;

    /**
     * @brief 设置刷盘间隔
     * @param intervalMs 间隔（毫秒）
     */
    void setFlushInterval(int intervalMs);

    /**
     * @brief 获取刷盘间隔
     * @return 间隔（毫秒）
     */
    int getFlushInterval() const;

    /**
     * @brief 等待队列中条目全部落盘（商用库恢复后更新 checkpoint 前调用）
     * @param timeoutMs 最大等待毫秒
     * @return 是否在超时前排空队列并完成写入
     */
    bool flushPending(int timeoutMs = 5000);

    /**
     * @brief 停止写入线程
     */
    void stop();

signals:
    /**
     * @brief 写入完成信号
     * @param count 写入的条目数
     */
    void writeCompleted(int count);

    /**
     * @brief 写入错误信号
     * @param errorMsg 错误消息
     */
    void writeError(const QString& errorMsg);

    /**
     * @brief 单条 WAL 落盘完成（用于主从复制推送）
     */
    void entryCommitted(const WalEntry& entry, qint64 seq);

protected:
    /**
     * @brief 线程运行函数（重写QThread的虚函数）
     */
    void run();

private:
    /**
     * @brief 写入一批条目
     * @param entries 条目列表
     * @return 是否全部写入成功
     */
    bool writeBatch(const QList<WalEntry>& entries);

    /**
     * @brief 刷新到磁盘
     */
    void flushToDisk();

private:
    WalManager*            m_walManager;   ///< WAL管理器指针
    QQueue<WalEntry>      m_queue;         ///< 写入队列
    mutable QMutex         m_mutex;         ///< 互斥锁
    QWaitCondition        m_condition;     ///< 条件变量
    bool                  m_stopped;       ///< 停止标志
    int                   m_flushInterval; ///< 刷盘间隔（毫秒）
    int                   m_maxBatchSize;  ///< 最大批量大小

    // 禁用拷贝
    WalWriter(const WalWriter&);
    WalWriter& operator=(const WalWriter&);
};

#endif // WALWRITER_H
