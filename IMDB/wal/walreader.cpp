/**
 * @file walreader.cpp
 * @brief WAL读取类实现
 * @author Alex (Engineer)
 * @date 2024
 */

#include "walreader.h"
#include "wal/walmanager.h"
#include "storage/memorytable.h"
#include "storage/record.h"
#include "common/logger.h"

/**
 * @brief 构造函数
 */
WalReader::WalReader(QObject* parent)
    : QObject(parent)
    , m_walManager(NULL)
{
    LOG_DEBUG("WalReader 创建");
}

/**
 * @brief 析构函数
 */
WalReader::~WalReader()
{
    LOG_DEBUG("WalReader 销毁");
}

/**
 * @brief 设置WAL管理器
 */
void WalReader::setWalManager(WalManager* manager)
{
    m_walManager = manager;
}

/**
 * @brief 读取所有WAL条目（遍历所有历史WAL文件）
 */
QList<WalEntry> WalReader::readAll() const
{
    if (m_walManager == NULL)
    {
        LOG_ERROR("WalReader: WalManager未设置");
        return QList<WalEntry>();
    }

    // 遍历所有 wal_*.log 文件，而非仅当前文件
    return m_walManager->readAllWalFiles();
}

/**
 * @brief 读取指定表的所有WAL条目
 */
QList<WalEntry> WalReader::readByTable(const QString& tableName) const
{
    if (m_walManager == NULL)
    {
        LOG_ERROR("WalReader: WalManager未设置");
        return QList<WalEntry>();
    }
    
    return m_walManager->readEntriesByTable(tableName);
}

/**
 * @brief 读取指定时间范围内的WAL条目
 */
QList<WalEntry> WalReader::readByTimeRange(const QDateTime& startTime,
                                            const QDateTime& endTime) const
{
    QList<WalEntry> result;
    
    if (m_walManager == NULL)
    {
        LOG_ERROR("WalReader: WalManager未设置");
        return result;
    }
    
    // 读取所有条目
    QList<WalEntry> allEntries = m_walManager->readAllEntries();
    
    // 过滤时间范围
    for (int i = 0; i < allEntries.size(); ++i)
    {
        WalEntry entry = allEntries.at(i);
        if (entry.timestamp >= startTime && entry.timestamp <= endTime)
        {
            result.append(entry);
        }
    }
    
    return result;
}

/**
 * @brief 读取指定类型的WAL条目
 */
QList<WalEntry> WalReader::readByOperation(WalOperation operation) const
{
    QList<WalEntry> result;
    
    if (m_walManager == NULL)
    {
        LOG_ERROR("WalReader: WalManager未设置");
        return result;
    }
    
    // 读取所有条目
    QList<WalEntry> allEntries = m_walManager->readAllEntries();
    
    // 过滤操作类型
    for (int i = 0; i < allEntries.size(); ++i)
    {
        WalEntry entry = allEntries.at(i);
        if (entry.operation == operation)
        {
            result.append(entry);
        }
    }
    
    return result;
}

/**
 * @brief 恢复到内存表
 */
bool WalReader::recoverToMemoryTable(MemoryTable* memoryTable) const
{
    if (memoryTable == NULL)
    {
        LOG_ERROR("WalReader: MemoryTable为空");
        return false;
    }
    
    if (m_walManager == NULL)
    {
        LOG_ERROR("WalReader: WalManager未设置");
        return false;
    }
    
    LOG_INFO(QString("开始从WAL恢复表: %1").arg(memoryTable->getTableName()));
    
    // 读取所有WAL条目
    QList<WalEntry> entries = m_walManager->readAllEntries();
    
    int recoveredCount = 0;
    
    // 重放WAL条目
    for (int i = 0; i < entries.size(); ++i)
    {
        WalEntry entry = entries.at(i);
        
        // 只恢复指定表的条目
        if (entry.tableName != memoryTable->getTableName())
        {
            continue;
        }
        
        // 验证校验和
        if (!entry.validateChecksum())
        {
            LOG_WARN(QString("WAL条目校验和错误，跳过: %1").arg(entry.toString()));
            continue;
        }
        
        // 根据操作类型恢复
        switch (entry.operation)
        {
        case WAL_INSERT:
        case WAL_UPDATE:
            {
                // 反序列化记录
                Record* record = new Record();
                if (record->fromByteArray(entry.data))
                {
                    if (entry.operation == WAL_INSERT)
                    {
                        memoryTable->insertRecord(record);
                    }
                    else
                    {
                        memoryTable->updateRecord(record);
                    }
                    ++recoveredCount;
                }
                else
                {
                    delete record;
                    LOG_WARN(QString("反序列化记录失败: %1").arg(entry.toString()));
                }
            }
            break;
            
        case WAL_DELETE:
            {
                // 反序列化记录（只需要ID）
                Record* record = new Record();
                if (record->fromByteArray(entry.data))
                {
                    memoryTable->deleteRecordById(record->getId());
                    delete record;
                    ++recoveredCount;
                }
                else
                {
                    delete record;
                    LOG_WARN(QString("反序列化记录失败: %1").arg(entry.toString()));
                }
            }
            break;
            
        default:
            // 其他操作暂不处理
            break;
        }
    }
    
    LOG_INFO(QString("WAL恢复完成: 恢复了 %1 条记录").arg(recoveredCount));
    return true;
}

/**
 * @brief 获取WAL统计信息
 */
QHash<QString, int> WalReader::getStatistics() const
{
    QHash<QString, int> stats;
    
    // 初始化统计信息
    stats.insert("totalEntries", 0);
    stats.insert("insertCount", 0);
    stats.insert("updateCount", 0);
    stats.insert("deleteCount", 0);
    stats.insert("createCount", 0);
    stats.insert("dropCount", 0);
    stats.insert("corruptedCount", 0);
    
    if (m_walManager == NULL)
    {
        return stats;
    }
    
    // 读取所有条目（遍历所有WAL文件）
    QList<WalEntry> entries = m_walManager->readAllWalFiles();
    
    // 统计
    stats["totalEntries"] = entries.size();
    
    for (int i = 0; i < entries.size(); ++i)
    {
        WalEntry entry = entries.at(i);
        
        // 检查校验和
        if (!entry.validateChecksum())
        {
            stats["corruptedCount"]++;
            continue;
        }
        
        // 按操作类型统计
        switch (entry.operation)
        {
        case WAL_INSERT:
            stats["insertCount"]++;
            break;
        case WAL_UPDATE:
            stats["updateCount"]++;
            break;
        case WAL_DELETE:
            stats["deleteCount"]++;
            break;
        case WAL_CREATE:
            stats["createCount"]++;
            break;
        case WAL_DROP:
            stats["dropCount"]++;
            break;
        default:
            break;
        }
    }
    
    return stats;
}

/**
 * @brief 验证WAL条目
 */
bool WalReader::validateEntry(const WalEntry& entry) const
{
    // 检查时间戳是否有效
    if (!entry.timestamp.isValid())
    {
        return false;
    }
    
    // 检查操作类型是否有效
    if (entry.operation <= WAL_UNKNOWN || entry.operation > WAL_DROP)
    {
        return false;
    }
    
    // 检查表名是否为空
    if (entry.tableName.isEmpty())
    {
        return false;
    }
    
    // 检查校验和
    if (!entry.validateChecksum())
    {
        return false;
    }
    
    return true;
}
