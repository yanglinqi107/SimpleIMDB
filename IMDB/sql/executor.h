/**
 * @file executor.h
 * @brief SQL执行器头文件
 * @author Alex (Engineer)
 * @date 2024
 */

#ifndef EXECUTOR_H
#define EXECUTOR_H

#include <QObject>
#include <QHash>
#include <QList>
#include <QByteArray>
#include <QVariantMap>
#include "sql/query.h"
#include "storage/memorytable.h"

class WalWriter;
class WalSyncer;
class WalReader;
class WalEntry;
class DbConnector;

/**
 * @brief SQL执行器类
 * 
 * 执行解析后的SQL查询，支持：
 * - INSERT操作
 * - SELECT操作
 * - UPDATE操作
 * - DELETE操作
 * - CREATE TABLE操作
 * - DROP TABLE操作
 * - SHOW TABLES操作
 */
class SqlExecutor : public QObject
{
    Q_OBJECT

public:
    /**
     * @brief 构造函数
     * @param parent 父对象
     */
    explicit SqlExecutor(QObject* parent = NULL);

    /**
     * @brief 析构函数
     */
    ~SqlExecutor();

    /**
     * @brief 设置内存表映射表
     * @param tables 表名 -> MemoryTable指针 的映射表
     */
    void setTables(const QHash<QString, MemoryTable*>& tables);

    /**
     * @brief 添加内存表
     * @param tableName 表名
     * @param table MemoryTable指针
     */
    void addTable(const QString& tableName, MemoryTable* table);

    /**
     * @brief 移除内存表
     * @param tableName 表名
     */
    void removeTable(const QString& tableName);

    /**
     * @brief 设置WAL写入器（桥接到WAL持久化管道）
     * @param writer WalWriter指针（可为NULL，表示不写WAL）
     */
    void setWalWriter(WalWriter* writer);

    /**
     * @brief 设置商用库连接器（用于LOAD_FROM_DB等）
     * @param connector DbConnector指针
     */
    void setDbConnector(DbConnector* connector);

    /**
     * @brief 设置 WAL 同步器（用于 LOAD_FROM_DB 同步状态校验）
     */
    void setWalSyncer(WalSyncer* syncer);

    /**
     * @brief 获取当前内存表数量
     */
    int getTableCount() const;

    /**
     * @brief 从WAL恢复所有表数据到内存
     * @param reader WalReader指针
     * @return 是否恢复成功
     *
     * 恢复流程：
     * 1. 读取所有WAL条目
     * 2. 根据WAL_CREATE条目创建内存表
     * 3. 重放INSERT/UPDATE/DELETE条目恢复记录
     * 4. 处理WAL_DROP条目
     */
    bool recoverFromWal(WalReader* reader);

    /**
     * @brief 应用单条 WAL（主从复制重放）
     * @param entry WAL 条目
     * @param writeLocalWal 是否写入本机 WAL 文件
     */
    bool applyWalEntry(const WalEntry& entry, bool writeLocalWal = false);

    void setReadOnly(bool readOnly);
    bool isReadOnly() const;

    /**
     * @brief 执行SQL查询
     * @param query SQL查询结构体
     * @param result [输出] 执行结果
     * @return 是否执行成功
     */
    bool execute(const SqlQuery& query, SqlResult& result);

    /**
     * @brief 执行INSERT操作
     * @param query SQL查询结构体
     * @param result [输出] 执行结果
     * @return 是否执行成功
     */
    bool executeInsert(const SqlQuery& query, SqlResult& result);

    /**
     * @brief 执行SELECT操作
     * @param query SQL查询结构体
     * @param result [输出] 执行结果
     * @return 是否执行成功
     */
    bool executeSelect(const SqlQuery& query, SqlResult& result);

    /**
     * @brief 执行UPDATE操作
     * @param query SQL查询结构体
     * @param result [输出] 执行结果
     * @return 是否执行成功
     */
    bool executeUpdate(const SqlQuery& query, SqlResult& result);

    /**
     * @brief 执行DELETE操作
     * @param query SQL查询结构体
     * @param result [输出] 执行结果
     * @return 是否执行成功
     */
    bool executeDelete(const SqlQuery& query, SqlResult& result);

    /**
     * @brief 执行CREATE TABLE操作
     * @param query SQL查询结构体
     * @param result [输出] 执行结果
     * @return 是否执行成功
     */
    bool executeCreate(const SqlQuery& query, SqlResult& result);

    /**
     * @brief 执行DROP TABLE操作
     * @param query SQL查询结构体
     * @param result [输出] 执行结果
     * @return 是否执行成功
     */
    bool executeDrop(const SqlQuery& query, SqlResult& result);

    /**
     * @brief 执行SHOW TABLES操作
     * @param query SQL查询结构体
     * @param result [输出] 执行结果
     * @return 是否执行成功
     */
    bool executeShow(const SqlQuery& query, SqlResult& result);

    // ========== 商用库恢复 ==========

    /**
     * @brief 从商用库恢复所有表数据（WAL为空时自动调用）
     * @param connector 商用库连接器
     * @return 恢复的表数量（0表示无数据或失败）
     */
    int recoverFromCommercialDb(DbConnector* connector);

    /**
     * @brief 从商用库加载指定表（P2: LOAD_FROM_DB 命令）
     * @param connector 商用库连接器
     * @param tableName 表名
     * @param response [输出] 响应消息
     * @return 是否成功
     */
    bool loadTableFromDb(DbConnector* connector,
                         const QString& tableName,
                         QString& response,
                         bool requireWalSynced = true);

    // ========== 管道协议命令执行 ==========

    /**
     * @brief 执行管道协议命令
     * @return 是否执行成功
     */
    bool executeCommand(int cmd,
                        const QString& tableName,
                        const QVariantMap& fields,
                        const QStringList& createColumns,
                        const QStringList& createTypes,
                        const QString& pkColumn,
                        const QString& indexColumn,
                        const QString& rangeColumn,
                        const QString& rangeFrom,
                        const QString& rangeTo,
                        const QStringList& inValues,
                        const QVariantMap& setFields,
                        QString& response);

private:
    /**
     * @brief 查找内存表
     * @param tableName 表名
     * @return MemoryTable指针，如果不存在返回NULL
     */
    MemoryTable* findTable(const QString& tableName) const;

    /**
     * @brief 构建记录（从SqlQuery）
     * @param query SQL查询结构体
     * @return Record指针（需要调用者删除）
     */
    Record* buildRecord(const SqlQuery& query) const;

    /**
     * @brief 将写操作写入WAL（异步，不阻塞主流程）
     * @param op WAL操作类型
     * @param tableName 表名
     * @param data 序列化数据（记录数据或列定义）
     */
    void writeWalEntry(int op, const QString& tableName, const QByteArray& data);

    bool rejectWrite(QString& response) const;
    bool isWriteSqlOperation(int op) const;
    bool isWriteProtoCommand(int cmd) const;

    /**
     * @brief 执行UPDATE命令（管道协议）
     * @param tableName 表名
     * @param setFields SET子句的字段映射
     * @param whereFields WHERE条件的字段映射
     * @param response [输出] 响应消息
     * @return 是否执行成功
     */
    bool executeUpdateCommand(const QString& tableName,
                             const QVariantMap& setFields,
                             const QVariantMap& whereFields,
                             QString& response);

private:
    QHash<QString, MemoryTable*> m_tables;  ///< 表映射表
    WalWriter* m_walWriter;                 ///< WAL写入器（可为NULL）
    DbConnector* m_dbConnector;             ///< 商用库连接器（可为NULL，仅用于LOAD_FROM_DB等读取操作）
    WalSyncer* m_walSyncer;                 ///< WAL同步器（可为NULL，用于反刷前校验）
    bool         m_readOnly;                ///< 从库只读
    bool         m_replayingWal;            ///< 正在重放 WAL，避免重复写 WAL

    // 禁用拷贝
    SqlExecutor(const SqlExecutor&);
    SqlExecutor& operator=(const SqlExecutor&);
};

#endif // EXECUTOR_H
