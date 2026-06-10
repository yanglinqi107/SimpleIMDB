/**
 * @file walreader.h
 * @brief WAL读取类头文件
 * @author Alex (Engineer)
 * @date 2024
 */

#ifndef WALREADER_H
#define WALREADER_H

#include <QObject>
#include <QList>
#include <QHash>
#include <QString>
#include "wal/walentry.h"

class WalManager;  // 前向声明

/**
 * @brief WAL读取类
 * 
 * 从WAL文件中读取日志记录，用于：
 * - 数据库恢复
 * - 主从复制
 * - WAL文件解析
 */
class WalReader : public QObject
{
    Q_OBJECT

public:
    /**
     * @brief 构造函数
     * @param parent 父对象
     */
    explicit WalReader(QObject* parent = NULL);

    /**
     * @brief 析构函数
     */
    ~WalReader();

    /**
     * @brief 设置WAL管理器
     * @param manager WalManager指针
     */
    void setWalManager(WalManager* manager);

    /**
     * @brief 读取所有WAL条目
     * @return WAL条目列表
     */
    QList<WalEntry> readAll() const;

    /**
     * @brief 读取指定表的所有WAL条目
     * @param tableName 表名
     * @return WAL条目列表
     */
    QList<WalEntry> readByTable(const QString& tableName) const;

    /**
     * @brief 读取指定时间范围内的WAL条目
     * @param startTime 开始时间
     * @param endTime 结束时间
     * @return WAL条目列表
     */
    QList<WalEntry> readByTimeRange(const QDateTime& startTime,
                                     const QDateTime& endTime) const;

    /**
     * @brief 读取指定类型的WAL条目
     * @param operation 操作类型
     * @return WAL条目列表
     */
    QList<WalEntry> readByOperation(WalOperation operation) const;

    /**
     * @brief 恢复到内存表
     * @param memoryTable MemoryTable指针
     * @return 是否恢复成功
     */
    bool recoverToMemoryTable(class MemoryTable* memoryTable) const;

    /**
     * @brief 获取WAL统计信息
     * 
     * 返回包含以下信息的哈希表：
     * - totalEntries: 总条目数
     * - insertCount: INSERT条目数
     * - updateCount: UPDATE条目数
     * - deleteCount: DELETE条目数
     * - createCount: CREATE条目数
     * - dropCount: DROP条目数
     * - corruptedCount: 损坏条目数
     * 
     * @return 统计信息哈希表
     */
    QHash<QString, int> getStatistics() const;

private:
    /**
     * @brief 验证WAL条目
     * @param entry WAL条目
     * @return 是否有效
     */
    bool validateEntry(const WalEntry& entry) const;

private:
    WalManager* m_walManager;  ///< WAL管理器指针

    // 禁用拷贝
    WalReader(const WalReader&);
    WalReader& operator=(const WalReader&);
};

#endif // WALREADER_H
