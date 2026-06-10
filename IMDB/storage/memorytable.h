/**
 * @file memorytable.h
 * @brief 内存表类头文件
 * @author Alex (Engineer)
 * @date 2024
 */

#ifndef MEMORYTABLE_H
#define MEMORYTABLE_H

#include <QObject>
#include <QHash>
#include <QMap>
#include <QList>
#include <QString>
#include <QStringList>
#include <QMutex>
#include "storage/record.h"
#include "storage/index.h"

/**
 * @brief 内存表类
 * 
 * 实现内存数据库的核心存储引擎，支持：
 * - CRUD操作（插入、查询、更新、删除）
 * - 索引管理（创建、删除、查找）
 * - 全表扫描
 * - 线程安全
 */
class MemoryTable : public QObject
{
    Q_OBJECT

public:
    /**
     * @brief 构造函数
     * @param tableName 表名
     * @param parent 父对象
     */
    explicit MemoryTable(const QString& tableName, QObject* parent = NULL);

    /**
     * @brief 析构函数
     */
    ~MemoryTable();

    /**
     * @brief 获取表名
     * @return 表名
     */
    QString getTableName() const;

    /**
     * @brief 插入记录
     * @param record 记录指针
     * @return 是否插入成功
     */
    bool insertRecord(Record* record);

    /**
     * @brief 根据ID查询记录
     * @param recordId 记录ID
     * @return 记录指针（如果不存在返回NULL）
     */
    Record* findRecordById(const QString& recordId) const;

    /**
     * @brief 根据索引查询记录
     * @param column 列名
     * @param key 索引键
     * @return 记录列表
     */
    QList<Record*> findRecordsByIndex(const QString& column, const QString& key) const;

    /**
     * @brief 更新记录
     * @param record 记录指针（必须已设置ID）
     * @return 是否更新成功
     */
    bool updateRecord(Record* record);

    /**
     * @brief Upsert（存在则更新，否则插入）
     * @param record 记录指针
     * @param pkColumn 主键列名（用于判重）
     * @return true=插入, false=更新或失败
     *
     * 根据主键列的值查找已存在的记录：
     * - 存在 → updateRecord
     * - 不存在 → insertRecord
     */
    bool upsertRecord(Record* record, const QString& pkColumn);

    /**
     * @brief 设置主键列
     * @param column 列名
     */
    void setPrimaryKey(const QString& column);

    /**
     * @brief 获取主键列
     * @return 主键列名（空字符串表示未设置）
     */
    QString getPrimaryKey() const;

    /**
     * @brief 范围扫描
     * @param column 列名
     * @param fromValue 起始值（包含）
     * @param toValue 结束值（包含）
     * @return 匹配的记录列表
     */
    QList<Record*> scanRecordsRange(const QString& column,
                                      const QString& fromValue,
                                      const QString& toValue) const;

    /**
     * @brief 范围删除
     * @param column 列名
     * @param fromValue 起始值（包含）
     * @param toValue 结束值（包含）
     * @return 删除的记录数
     */
    int deleteRecordsRange(const QString& column,
                           const QString& fromValue,
                           const QString& toValue);

    /**
     * @brief IN 集合扫描
     */
    QList<Record*> scanRecordsIn(const QString& column,
                                   const QStringList& values) const;

    /**
     * @brief IN 集合删除
     */
    int deleteRecordsIn(const QString& column,
                        const QStringList& values);

    /**
     * @brief 根据ID删除记录
     * @param recordId 记录ID
     * @return 是否删除成功
     */
    bool deleteRecordById(const QString& recordId);

    /**
     * @brief 全表扫描（带简单过滤）
     * @param whereClause WHERE子句（简化版，仅支持AND条件）
     * @return 匹配的记录列表
     */
    QList<Record*> scanRecords(const QString& whereClause = QString()) const;

    /**
     * @brief 获取所有记录
     * @return 记录列表
     */
    QList<Record*> getAllRecords() const;

    /**
     * @brief 获取记录数量
     * @return 记录数量
     */
    int getRecordCount() const;

    /**
     * @brief 创建索引
     * @param column 列名
     * @return 是否创建成功
     */
    bool createIndex(const QString& column);

    /**
     * @brief 删除索引
     * @param column 列名
     * @return 是否删除成功
     */
    bool dropIndex(const QString& column);

    /**
     * @brief 检查索引是否存在
     * @param column 列名
     * @return 是否存在
     */
    bool hasIndex(const QString& column) const;

    /**
     * @brief 获取所有索引列名
     * @return 列名列表
     */
    QStringList getIndexColumns() const;

    /**
     * @brief 设置列类型（从CREATE命令的col:TYPE解析）
     * @param types 列名→类型名 映射（如 {"status":"INT", "name":"STRING"}）
     */
    void setColumnTypes(const QMap<QString, QString>& types);

    /**
     * @brief 校验值是否符合列类型
     * @param column 列名
     * @param value 值
     * @param error [输出] 错误消息
     * @return 是否有效
     */
    bool validateValue(const QString& column, const QString& value, QString& error) const;

    /**
     * @brief 获取列类型映射
     */
    QMap<QString, QString> getColumnTypes() const;

    /**
     * @brief 清空表（删除所有记录）
     */
    void clear();

    /**
     * @brief 获取表大小（字节）
     * @return 表大小
     */
    qint64 getSize() const;

private:
    /**
     * @brief 更新索引
     * @param record 记录指针
     */
    void updateIndexes(Record* record);

    /**
     * @brief 从索引中删除记录
     * @param record 记录指针
     */
    void removeFromIndexes(Record* record);

    /**
     * @brief 解析WHERE子句（简化版）
     * @param whereClause WHERE子句
     * @return 条件哈希表（列名 -> 值）
     */
    QHash<QString, QString> parseWhereClause(const QString& whereClause) const;

private:
    QString                     m_tableName;    ///< 表名
    QString                     m_pkColumn;     ///< 主键列名（空=未设置）
    QMap<QString, QString>      m_columnTypes;  ///< 列类型映射（列名→类型名）
    QHash<QString, Record*>     m_records;      ///< 记录映射表（ID -> Record）
    QHash<QString, Index*>      m_indexes;      ///< 索引映射表（列名 -> Index）
    mutable QMutex              m_mutex;        ///< 互斥锁（线程安全）

    // 禁用拷贝
    MemoryTable(const MemoryTable&);
    MemoryTable& operator=(const MemoryTable&);
};

#endif // MEMORYTABLE_H
