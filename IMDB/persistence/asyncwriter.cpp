/**
 * @file asyncwriter.cpp
 * @brief 异步持久化写入线程实现
 * @author Alex (Engineer)
 * @date 2024
 */

#include "asyncwriter.h"
#include "common/logger.h"

/**
 * @brief 构造函数
 */
AsyncWriter::AsyncWriter(QObject* parent)
    : QThread(parent)
    , m_connector(NULL)
    , m_stopped(false)
    , m_writeInterval(5000)   // 默认5秒
    , m_maxBatchSize(100)      // 默认批量大小100
{
    LOG_DEBUG("AsyncWriter 创建");
}

/**
 * @brief 析构函数
 */
AsyncWriter::~AsyncWriter()
{
    stop();
    wait();  // 等待线程退出
    LOG_DEBUG("AsyncWriter 销毁");
}

/**
 * @brief 设置数据库连接
 */
void AsyncWriter::setDbConnector(DbConnector* connector)
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);
    
    m_connector = connector;
}

/**
 * @brief 添加写操作到队列
 */
bool AsyncWriter::enqueueOperation(const WriteOperation& op)
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);
    
    m_queue.enqueue(op);
    
    // 唤醒等待的线程
    m_condition.wakeOne();
    
    return true;
}

/**
 * @brief 获取队列大小
 */
int AsyncWriter::getQueueSize() const
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);
    
    return m_queue.size();
}

/**
 * @brief 设置写入间隔
 */
void AsyncWriter::setWriteInterval(int intervalMs)
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);
    
    m_writeInterval = intervalMs;
}

/**
 * @brief 获取写入间隔
 */
int AsyncWriter::getWriteInterval() const
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);
    
    return m_writeInterval;
}

/**
 * @brief 停止写入线程
 */
void AsyncWriter::stop()
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);
    
    m_stopped = true;
    m_condition.wakeAll();  // 唤醒所有等待的线程
}

/**
 * @brief 线程运行函数
 */
void AsyncWriter::run()
{
    LOG_INFO("AsyncWriter 线程启动");
    
    if (m_connector == NULL)
    {
        LOG_ERROR("AsyncWriter: DbConnector未设置");
        return;
    }
    
    QList<WriteOperation> batch;
    batch.reserve(m_maxBatchSize);
    
    while (!m_stopped)
    {
        // 从队列中取出操作
        {
            QMutexLocker locker(&m_mutex);
            
            // 等待条件：队列非空 或 停止标志
            while (m_queue.isEmpty() && !m_stopped)
            {
                // 等待超时或条件满足
                m_condition.wait(&m_mutex, m_writeInterval);
            }
            
            // 如果停止，退出循环
            if (m_stopped)
            {
                break;
            }
            
            // 取出一批操作
            int count = 0;
            while (!m_queue.isEmpty() && count < m_maxBatchSize)
            {
                batch.append(m_queue.dequeue());
                ++count;
            }
        }
        
        // 写入一批操作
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
    }
    
    // 退出前写入剩余操作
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
    }
    
    LOG_INFO("AsyncWriter 线程停止");
}

/**
 * @brief 写入一批操作
 */
bool AsyncWriter::writeBatch(const QList<WriteOperation>& operations)
{
    if (m_connector == NULL)
    {
        return false;
    }
    
    // 开始事务
    if (!m_connector->beginTransaction())
    {
        LOG_ERROR("开始事务失败");
        return false;
    }
    
    // 执行每个操作
    for (int i = 0; i < operations.size(); ++i)
    {
        if (!executeOperation(operations.at(i)))
        {
            LOG_ERROR(QString("执行操作失败: %1").arg(i));
            m_connector->rollbackTransaction();
            return false;
        }
    }
    
    // 提交事务
    if (!m_connector->commitTransaction())
    {
        LOG_ERROR("提交事务失败");
        return false;
    }
    
    LOG_DEBUG(QString("写入了 %1 个操作").arg(operations.size()));
    return true;
}

/**
 * @brief 执行单个写操作
 * @note  设计假设：所有持久化表均有 (id, data) 两列。
 *        - id   对应 op.recordId（字符串主键值）
 *        - data 对应 op.data（QByteArray，序列化的记录数据）
 *        若表结构不同，需修改本函数或重构 WriteOperation 增加列信息。
 */
bool AsyncWriter::executeOperation(const WriteOperation& op)
{
    if (m_connector == NULL)
    {
        LOG_ERROR("AsyncWriter::executeOperation: DbConnector 未设置");
        return false;
    }

    if (op.tableName.isEmpty())
    {
        LOG_ERROR("AsyncWriter::executeOperation: 表名不能为空");
        return false;
    }

    QString sql;

    // 根据操作类型构建SQL
    switch (op.type)
    {
    case WRITE_INSERT:
        {
            // 防御性检查：INSERT 时 recordId 必须已赋值
            if (op.recordId.isEmpty())
            {
                LOG_ERROR("AsyncWriter::executeOperation: INSERT 操作 recordId 为空，无法写入数据库");
                return false;
            }

            // 注意：此处假设所有表均有 (id, data) 两列
            sql = QString("INSERT INTO %1 (id, data) VALUES (:id, :data)")
                   .arg(op.tableName);

            QSqlQuery query;
            if (!m_connector->prepareStatement(sql, query))
            {
                LOG_ERROR(QString("AsyncWriter: 准备 INSERT SQL 失败，table=%1, sql=%2")
                           .arg(op.tableName).arg(sql));
                return false;
            }

            query.bindValue(QString(":id"),   QVariant(op.recordId));
            query.bindValue(QString(":data"), QVariant(op.data));

            if (!query.exec())
            {
                LOG_ERROR(QString("INSERT 失败: table=%1, id=%2, error=%3")
                           .arg(op.tableName).arg(op.recordId).arg(query.lastError().text()));
                return false;
            }
        }
        break;
        
    case WRITE_UPDATE:
        {
            // 注意：此处假设表有 id 列（主键）和 data 列（数据）
            sql = QString("UPDATE %1 SET data=:data WHERE id=:id")
                   .arg(op.tableName);

            QSqlQuery query;
            if (!m_connector->prepareStatement(sql, query))
            {
                LOG_ERROR(QString("AsyncWriter: 准备 UPDATE SQL 失败，table=%1, sql=%2")
                           .arg(op.tableName).arg(sql));
                return false;
            }

            query.bindValue(QString(":data"), QVariant(op.data));
            query.bindValue(QString(":id"),   QVariant(op.recordId));

            if (!query.exec())
            {
                LOG_ERROR(QString("UPDATE 失败: table=%1, id=%2, error=%3")
                           .arg(op.tableName).arg(op.recordId).arg(query.lastError().text()));
                return false;
            }
        }
        break;
        
    case WRITE_DELETE:
        {
            // 注意：此处假设表有 id 列（主键）
            if (op.recordId.isEmpty())
            {
                LOG_ERROR("AsyncWriter::executeOperation: DELETE 操作 recordId 为空，无法删除");
                return false;
            }

            sql = QString("DELETE FROM %1 WHERE id=:id")
                   .arg(op.tableName);

            QSqlQuery query;
            if (!m_connector->prepareStatement(sql, query))
            {
                LOG_ERROR(QString("AsyncWriter: 准备 DELETE SQL 失败，table=%1, sql=%2")
                               .arg(op.tableName).arg(sql));
                return false;
            }

            query.bindValue(QString(":id"), QVariant(op.recordId));

            if (!query.exec())
            {
                LOG_ERROR(QString("DELETE 失败: table=%1, id=%2, error=%3")
                               .arg(op.tableName).arg(op.recordId).arg(query.lastError().text()));
                return false;
            }
        }
        break;
        
    default:
        LOG_ERROR(QString("未知操作类型: %1").arg(op.type));
        return false;
    }
    
    return true;
}
