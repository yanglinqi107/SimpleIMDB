/**
 * @file walwriter.cpp
 * @brief WAL写入线程实现
 * @author Alex (Engineer)
 * @date 2024
 */

#include "walwriter.h"
#include "wal/walmanager.h"
#include "replication/replstate.h"
#include "common/logger.h"
#include <QTime>

/**
 * @brief 构造函数
 */
WalWriter::WalWriter(QObject* parent)
    : QThread(parent)
    , m_walManager(NULL)
    , m_stopped(false)
    , m_flushInterval(1000)    // 默认1秒
    , m_maxBatchSize(100)       // 默认批量大小100
{
    LOG_DEBUG("WalWriter 创建");
}

/**
 * @brief 析构函数
 */
WalWriter::~WalWriter()
{
    stop();
    wait();  // 等待线程退出
    LOG_DEBUG("WalWriter 销毁");
}

/**
 * @brief 设置WAL管理器
 */
void WalWriter::setWalManager(WalManager* manager)
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);
    
    m_walManager = manager;
}

/**
 * @brief 添加WAL条目到写入队列
 */
bool WalWriter::enqueueEntry(const WalEntry& entry)
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);
    
    m_queue.enqueue(entry);
    
    // 唤醒等待的线程
    m_condition.wakeOne();
    
    return true;
}

/**
 * @brief 获取队列大小
 */
int WalWriter::getQueueSize() const
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);
    
    return m_queue.size();
}

/**
 * @brief 设置刷盘间隔
 */
void WalWriter::setFlushInterval(int intervalMs)
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);
    
    m_flushInterval = intervalMs;
}

/**
 * @brief 获取刷盘间隔
 */
int WalWriter::getFlushInterval() const
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);
    
    return m_flushInterval;
}

/**
 * @brief 等待队列中条目全部落盘
 */
bool WalWriter::flushPending(int timeoutMs)
{
    if (timeoutMs < 100)
    {
        timeoutMs = 100;
    }

    QTime deadline = QTime::currentTime().addMSecs(timeoutMs);

    while (QTime::currentTime() < deadline)
    {
        {
            QMutexLocker locker(&m_mutex);
            m_condition.wakeAll();
        }

        if (getQueueSize() == 0)
        {
            msleep(50);
            if (getQueueSize() == 0)
            {
                return true;
            }
        }

        msleep(20);
    }

    int remaining = getQueueSize();
    if (remaining > 0)
    {
        LOG_WARN(QString("WalWriter: flushPending 超时，队列剩余 %1 条").arg(remaining));
    }
    return remaining == 0;
}

/**
 * @brief 停止写入线程
 */
void WalWriter::stop()
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);
    
    m_stopped = true;
    m_condition.wakeAll();  // 唤醒所有等待的线程
}

/**
 * @brief 线程运行函数
 */
void WalWriter::run()
{
    LOG_INFO("WalWriter 线程启动");
    
    if (m_walManager == NULL)
    {
        LOG_ERROR("WalWriter: WalManager未设置");
        return;
    }
    
    QList<WalEntry> batch;
    batch.reserve(m_maxBatchSize);
    
    while (!m_stopped)
    {
        // 从队列中取出条目
        {
            QMutexLocker locker(&m_mutex);
            
            // 等待条件：队列非空 或 停止标志
            while (m_queue.isEmpty() && !m_stopped)
            {
                // 等待超时或条件满足
                m_condition.wait(&m_mutex, m_flushInterval);
            }
            
            // 如果停止，退出循环
            if (m_stopped)
            {
                break;
            }
            
            // 取出一批条目
            int count = 0;
            while (!m_queue.isEmpty() && count < m_maxBatchSize)
            {
                batch.append(m_queue.dequeue());
                ++count;
            }
        }
        
        // 写入一批条目
        if (!batch.isEmpty())
        {
            if (writeBatch(batch))
            {
                emit writeCompleted(batch.size());
            }
            else
            {
                emit writeError("写入批次失败");
            }
            
            batch.clear();
        }
        
        // 定期刷盘
        flushToDisk();
    }
    
    // 退出前写入剩余条目
    {
        QMutexLocker locker(&m_mutex);
        while (!m_queue.isEmpty())
        {
            batch.append(m_queue.dequeue());
        }
    }
    
    if (!batch.isEmpty())
    {
        writeBatch(batch);
        flushToDisk();
    }
    
    LOG_INFO("WalWriter 线程停止");
}

/**
 * @brief 写入一批条目
 */
bool WalWriter::writeBatch(const QList<WalEntry>& entries)
{
    if (m_walManager == NULL)
    {
        return false;
    }
    
    for (int i = 0; i < entries.size(); ++i)
    {
        const WalEntry& entry = entries.at(i);
        if (!m_walManager->writeEntry(entry))
        {
            LOG_ERROR(QString("写入WAL条目失败: %1").arg(i));
            return false;
        }
        qint64 seq = ReplState::instance().allocateSeq();
        ReplState::instance().save();
        emit entryCommitted(entry, seq);
    }
    
    LOG_DEBUG(QString("写入了 %1 个WAL条目").arg(entries.size()));
    return true;
}

/**
 * @brief 刷新到磁盘
 */
void WalWriter::flushToDisk()
{
    if (m_walManager == NULL)
    {
        return;
    }
    
    if (!m_walManager->syncToDisk())
    {
        LOG_WARN("刷盘失败");
    }
}
