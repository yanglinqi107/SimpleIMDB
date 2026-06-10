/**
 * @file executor.cpp
 * @brief SQL执行器实现
 * @author Alex (Engineer)
 * @date 2024
 */

#include "executor.h"
#include "common/logger.h"
#include "common/utils.h"
#include "wal/walwriter.h"
#include "wal/walreader.h"
#include "wal/walentry.h"
#include "network/protocolparser.h"
#include "persistence/dbconnector.h"
#include "replication/replstate.h"
#include "wal/walsyncer.h"

namespace {

/**
 * @brief 从 WAL_CREATE 的 data 解析列定义并写入表（支持 name:type 或仅 name）
 */
void applyWalCreateColumnDefs(MemoryTable* table, const QByteArray& data)
{
    if (table == NULL || data.isEmpty())
    {
        return;
    }

    QString colStr = QString::fromUtf8(data.constData(), data.size());
    QStringList colDefs = colStr.split(",", QString::SkipEmptyParts);
    QMap<QString, QString> colTypeMap;
    for (int i = 0; i < colDefs.size(); ++i)
    {
        QString def = colDefs.at(i).trimmed();
        if (def.isEmpty())
        {
            continue;
        }
        int colonPos = def.indexOf(':');
        if (colonPos != -1)
        {
            QString name = def.left(colonPos).trimmed();
            QString type = def.mid(colonPos + 1).trimmed();
            if (!name.isEmpty())
            {
                colTypeMap.insert(name,
                                  type.isEmpty() ? QString("STRING:256") : type);
            }
        }
        else
        {
            colTypeMap.insert(def, QString("STRING:256"));
        }
    }

    if (!colTypeMap.isEmpty())
    {
        table->setColumnTypes(colTypeMap);
    }
}

} // namespace

/**
 * @brief 构造函数
 */
SqlExecutor::SqlExecutor(QObject* parent)
    : QObject(parent)
    , m_walWriter(NULL)
    , m_dbConnector(NULL)
    , m_walSyncer(NULL)
    , m_readOnly(false)
    , m_replayingWal(false)
{
    LOG_DEBUG("SqlExecutor 创建");
}

/**
 * @brief 析构函数
 */
SqlExecutor::~SqlExecutor()
{
    LOG_DEBUG("SqlExecutor 销毁");
}

/**
 * @brief 设置内存表映射表
 */
void SqlExecutor::setTables(const QHash<QString, MemoryTable*>& tables)
{
    m_tables = tables;
}

/**
 * @brief 添加内存表
 */
void SqlExecutor::addTable(const QString& tableName, MemoryTable* table)
{
    if (m_tables.contains(tableName))
    {
        LOG_WARN(QString("表已存在: %1").arg(tableName));
        return;
    }
    
    m_tables.insert(tableName, table);
    LOG_INFO(QString("添加表: %1").arg(tableName));
}

/**
 * @brief 移除内存表
 */
void SqlExecutor::removeTable(const QString& tableName)
{
    if (m_tables.contains(tableName))
    {
        MemoryTable* table = m_tables.value(tableName);
        m_tables.remove(tableName);
        delete table;
        
        LOG_INFO(QString("删除表: %1").arg(tableName));
    }
}

/**
 * @brief 设置WAL写入器
 */
void SqlExecutor::setWalWriter(WalWriter* writer)
{
    m_walWriter = writer;
    if (writer != NULL)
    {
        LOG_INFO("SqlExecutor: WAL写入器已设置，写操作将自动记录到WAL");
    }
}

/**
 * @brief 从WAL恢复所有表数据到内存
 *
 * 恢复流程：
 * 1. 读取所有WAL条目
 * 2. 先处理WAL_CREATE创建所有表
 * 3. 再重放INSERT/UPDATE/DELETE恢复数据
 * 4. 最后处理WAL_DROP删除已删除的表
 */
bool SqlExecutor::recoverFromWal(WalReader* reader)
{
    if (reader == NULL)
    {
        LOG_ERROR("SqlExecutor::recoverFromWal: WalReader为空");
        return false;
    }

    LOG_INFO("SqlExecutor: 开始从WAL恢复数据...");

    // 读取所有WAL条目
    QList<WalEntry> entries = reader->readAll();
    if (entries.isEmpty())
    {
        LOG_INFO("SqlExecutor: WAL为空，无需恢复");
        return true;
    }

    LOG_INFO(QString("SqlExecutor: 从WAL读取到 %1 条记录").arg(entries.size()));

    // 第一轮：处理CREATE TABLE，建立所有表结构
    for (int i = 0; i < entries.size(); ++i)
    {
        const WalEntry& entry = entries.at(i);

        if (entry.operation == WAL_CREATE)
        {
            MemoryTable* table = NULL;
            if (m_tables.contains(entry.tableName))
            {
                table = m_tables.value(entry.tableName);
                LOG_DEBUG(QString("SqlExecutor: 恢复时表已存在，补全列定义: %1")
                          .arg(entry.tableName));
            }
            else
            {
                table = new MemoryTable(entry.tableName, this);
                m_tables.insert(entry.tableName, table);
                LOG_INFO(QString("SqlExecutor: 从WAL恢复创建表: %1").arg(entry.tableName));
            }

            if (table != NULL && table->getColumnTypes().isEmpty())
            {
                applyWalCreateColumnDefs(table, entry.data);
                LOG_INFO(QString("SqlExecutor: 表 %1 列定义已恢复 (%2 列)")
                         .arg(entry.tableName)
                         .arg(table->getColumnTypes().size()));
            }
        }
    }

    // 第二轮：重放INSERT/UPDATE/DELETE + 恢复主键/索引
    int recoveredCount = 0;
    for (int i = 0; i < entries.size(); ++i)
    {
        const WalEntry& entry = entries.at(i);

        // 验证校验和
        if (!entry.validateChecksum())
        {
            LOG_WARN(QString("SqlExecutor: WAL条目校验和错误，跳过: idx=%1").arg(i));
            continue;
        }

        // 恢复主键
        if (entry.operation == WAL_SET_PK)
        {
            MemoryTable* table = findTable(entry.tableName);
            if (table != NULL && !entry.data.isEmpty())
            {
                QString pkCol = QString::fromUtf8(entry.data.constData(), entry.data.size());
                table->setPrimaryKey(pkCol);
                LOG_INFO(QString("SqlExecutor: 从WAL恢复主键: %1.%2")
                          .arg(entry.tableName).arg(pkCol));
            }
            continue;
        }

        // 恢复索引
        if (entry.operation == WAL_CREATE_INDEX)
        {
            MemoryTable* table = findTable(entry.tableName);
            if (table != NULL && !entry.data.isEmpty())
            {
                QString idxCol = QString::fromUtf8(entry.data.constData(), entry.data.size());
                table->createIndex(idxCol);
                LOG_INFO(QString("SqlExecutor: 从WAL恢复索引: %1.%2")
                          .arg(entry.tableName).arg(idxCol));
            }
            continue;
        }

        MemoryTable* table = findTable(entry.tableName);
        if (table == NULL)
        {
            // 表可能已被DROP或尚未CREATE，跳过
            continue;
        }

        switch (entry.operation)
        {
        case WAL_INSERT:
        case WAL_UPDATE:
            {
                Record* record = new Record();
                if (record->fromByteArray(entry.data))
                {
                    if (entry.operation == WAL_INSERT)
                    {
                        // INSERT时如果ID已存在则跳过（幂等性）
                        if (table->findRecordById(record->getId()) == NULL)
                        {
                            table->insertRecord(record);
                            ++recoveredCount;
                        }
                        else
                        {
                            delete record;
                        }
                    }
                    else
                    {
                        table->updateRecord(record);
                        ++recoveredCount;
                    }
                }
                else
                {
                    delete record;
                    LOG_WARN(QString("SqlExecutor: 反序列化记录失败: idx=%1, table=%2")
                              .arg(i).arg(entry.tableName));
                }
            }
            break;

        case WAL_DELETE:
            {
                Record* record = new Record();
                if (record->fromByteArray(entry.data))
                {
                    table->deleteRecordById(record->getId());
                    ++recoveredCount;
                    delete record;
                }
                else
                {
                    delete record;
                    LOG_WARN(QString("SqlExecutor: 反序列化DELETE记录失败: idx=%1").arg(i));
                }
            }
            break;

        default:
            break;
        }
    }

    // 第三轮：处理DROP TABLE
    for (int i = 0; i < entries.size(); ++i)
    {
        const WalEntry& entry = entries.at(i);
        if (entry.operation == WAL_DROP && m_tables.contains(entry.tableName))
        {
            MemoryTable* table = m_tables.value(entry.tableName);
            m_tables.remove(entry.tableName);
            delete table;
            LOG_INFO(QString("SqlExecutor: 从WAL恢复DROP TABLE: %1").arg(entry.tableName));
        }
    }

    LOG_INFO(QString("SqlExecutor: WAL恢复完成, 恢复了 %1 条记录, 当前 %2 张表")
              .arg(recoveredCount).arg(m_tables.size()));
    return true;
}

void SqlExecutor::setReadOnly(bool readOnly)
{
    m_readOnly = readOnly;
}

bool SqlExecutor::isReadOnly() const
{
    return m_readOnly;
}

bool SqlExecutor::applyWalEntry(const WalEntry& entry, bool writeLocalWal)
{
    if (!entry.validateChecksum())
    {
        LOG_WARN(QString("applyWalEntry: 校验和错误, table=%1").arg(entry.tableName));
        return false;
    }

    m_replayingWal = true;

    if (entry.operation == WAL_CREATE)
    {
        MemoryTable* table = findTable(entry.tableName);
        if (table == NULL)
        {
            table = new MemoryTable(entry.tableName, this);
            m_tables.insert(entry.tableName, table);
            LOG_DEBUG(QString("复制重放 CREATE: %1").arg(entry.tableName));
        }
        if (table != NULL && table->getColumnTypes().isEmpty())
        {
            applyWalCreateColumnDefs(table, entry.data);
        }
    }
    else if (entry.operation == WAL_SET_PK)
    {
        MemoryTable* table = findTable(entry.tableName);
        if (table != NULL && !entry.data.isEmpty())
        {
            QString pkCol = QString::fromUtf8(entry.data.constData(), entry.data.size());
            table->setPrimaryKey(pkCol);
        }
    }
    else if (entry.operation == WAL_CREATE_INDEX)
    {
        MemoryTable* table = findTable(entry.tableName);
        if (table != NULL && !entry.data.isEmpty())
        {
            QString idxCol = QString::fromUtf8(entry.data.constData(), entry.data.size());
            table->createIndex(idxCol);
        }
    }
    else if (entry.operation == WAL_DROP)
    {
        if (m_tables.contains(entry.tableName))
        {
            MemoryTable* table = m_tables.value(entry.tableName);
            m_tables.remove(entry.tableName);
            delete table;
        }
    }
    else
    {
        MemoryTable* table = findTable(entry.tableName);
        if (table == NULL)
        {
            m_replayingWal = false;
            return false;
        }

        switch (entry.operation)
        {
        case WAL_INSERT:
        case WAL_UPDATE:
            {
                Record* record = new Record();
                if (record->fromByteArray(entry.data))
                {
                    if (entry.operation == WAL_INSERT)
                    {
                        if (table->findRecordById(record->getId()) == NULL)
                        {
                            table->insertRecord(record);
                        }
                        else
                        {
                            delete record;
                        }
                    }
                    else
                    {
                        table->updateRecord(record);
                    }
                }
                else
                {
                    delete record;
                    m_replayingWal = false;
                    return false;
                }
            }
            break;
        case WAL_DELETE:
            {
                Record* record = new Record();
                if (record->fromByteArray(entry.data))
                {
                    table->deleteRecordById(record->getId());
                    delete record;
                }
                else
                {
                    delete record;
                    m_replayingWal = false;
                    return false;
                }
            }
            break;
        default:
            break;
        }
    }

    if (writeLocalWal && m_walWriter != NULL)
    {
        WalEntry localEntry = entry;
        localEntry.timestamp = QDateTime::currentDateTime();
        localEntry.checksum = localEntry.calculateChecksum();
        m_walWriter->enqueueEntry(localEntry);
    }

    m_replayingWal = false;
    return true;
}

bool SqlExecutor::rejectWrite(QString& response) const
{
    if (m_readOnly || !ReplState::instance().canWrite())
    {
        response = "-ERR|403|Read-only slave node";
        return true;
    }
    return false;
}

bool SqlExecutor::isWriteSqlOperation(int op) const
{
    return (op == SQL_INSERT || op == SQL_UPDATE || op == SQL_DELETE ||
            op == SQL_CREATE || op == SQL_DROP);
}

bool SqlExecutor::isWriteProtoCommand(int cmd) const
{
    return (cmd == PCMD_CREATE || cmd == PCMD_SET_PK || cmd == PCMD_CREATE_INDEX ||
            cmd == PCMD_INSERT || cmd == PCMD_UPDATE_OR_INSERT || cmd == PCMD_DELETE ||
            cmd == PCMD_DELETE_RANGE || cmd == PCMD_DELETE_IN || cmd == PCMD_DROP ||
            cmd == PCMD_UPDATE || cmd == PCMD_LOAD_FROM_DB);
}

/**
 * @brief 将写操作写入WAL
 *
 * 通过WalWriter异步写入，不阻塞主流程。
 * 如果WalWriter未设置，静默跳过。
 */
void SqlExecutor::writeWalEntry(int op, const QString& tableName, const QByteArray& data)
{
    if (m_replayingWal || m_walWriter == NULL)
    {
        return;
    }

    WalEntry entry;
    entry.timestamp = QDateTime::currentDateTime();
    entry.operation = static_cast<WalOperation>(op);
    entry.tableName = tableName;
    entry.data = data;

    if (!m_walWriter->enqueueEntry(entry))
    {
        LOG_WARN(QString("SqlExecutor: WAL写入失败: table=%1, op=%2")
                  .arg(tableName).arg(op));
    }
}

/**
 * @brief 执行SQL查询
 */
bool SqlExecutor::execute(const SqlQuery& query, SqlResult& result)
{
    result.clear();

    if (m_readOnly && isWriteSqlOperation(query.operation))
    {
        result.success = false;
        result.errorCode = 403;
        result.errorMessage = "Read-only slave node";
        return false;
    }
    
    switch (query.operation)
    {
    case SQL_INSERT:
        return executeInsert(query, result);
        
    case SQL_SELECT:
        return executeSelect(query, result);
        
    case SQL_UPDATE:
        return executeUpdate(query, result);
        
    case SQL_DELETE:
        return executeDelete(query, result);
        
    case SQL_CREATE:
        return executeCreate(query, result);
        
    case SQL_DROP:
        return executeDrop(query, result);
        
    case SQL_SHOW:
        return executeShow(query, result);
        
    default:
        result.setError(ERR_SQL_SYNTAX, 
                        QString("Unsupported operation: %1")
                        .arg(SqlHelper::operationToString(query.operation)));
        return false;
    }
}

/**
 * @brief 执行INSERT操作
 */
bool SqlExecutor::executeInsert(const SqlQuery& query, SqlResult& result)
{
    // 查找表
    MemoryTable* table = findTable(query.tableName);
    if (table == NULL)
    {
        result.setError(ERR_SQL_TABLE_NOT_FOUND,
                        QString("Table not found: %1").arg(query.tableName));
        return false;
    }

    // 构建记录
    Record* record = buildRecord(query);
    if (record == NULL)
    {
        result.setError(ERR_SQL_INSERT_FAILED, "Failed to build record");
        return false;
    }

    // 1. 先插入内存（内存库是主）
    if (!table->insertRecord(record))
    {
        delete record;
        result.setError(ERR_SQL_INSERT_FAILED, "Insert failed (duplicate ID?)");
        return false;
    }

    // 2. 写入WAL（异步，不阻塞）
    writeWalEntry(WAL_INSERT, query.tableName, record->toByteArray());

    result.setSuccess(QString("Inserted 1 row into %1").arg(query.tableName));
    result.affectedRows = 1;

    return true;
}

/**
 * @brief 执行SELECT操作
 */
bool SqlExecutor::executeSelect(const SqlQuery& query, SqlResult& result)
{
    // 查找表
    MemoryTable* table = findTable(query.tableName);
    if (table == NULL)
    {
        result.setError(ERR_SQL_TABLE_NOT_FOUND, 
                        QString("Table not found: %1").arg(query.tableName));
        return false;
    }
    
    // 扫描记录
    QList<Record*> records = table->scanRecords(query.whereClause);
    
    // 转换为结果行
    for (int i = 0; i < records.size(); ++i)
    {
        Record* record = records.at(i);
        result.rows.append(record->getFields());
    }
    
    result.setSuccess(QString("Selected %1 rows").arg(result.rows.size()));
    result.affectedRows = result.rows.size();
    
    return true;
}

/**
 * @brief 执行UPDATE操作
 */
bool SqlExecutor::executeUpdate(const SqlQuery& query, SqlResult& result)
{
    // 查找表
    MemoryTable* table = findTable(query.tableName);
    if (table == NULL)
    {
        result.setError(ERR_SQL_TABLE_NOT_FOUND,
                        QString("Table not found: %1").arg(query.tableName));
        return false;
    }

    // 扫描要更新的记录
    QList<Record*> records = table->scanRecords(query.whereClause);

    if (records.isEmpty())
    {
        result.setSuccess("No rows updated");
        result.affectedRows = 0;
        return true;
    }

    // 1. 先保存"更新前"的数据（用于回滚）
    QList<QByteArray> beforeUpdateData;
    for (int i = 0; i < records.size(); ++i)
    {
        beforeUpdateData.append(records.at(i)->toByteArray());
    }

    // 2. 更新记录
    for (int i = 0; i < records.size(); ++i)
    {
        Record* record = records.at(i);

        // 更新字段
        for (int j = 0; j < query.columns.size() && j < query.values.size(); ++j)
        {
            record->setField(query.columns.at(j), query.values.at(j));
        }

        // 写入WAL
        writeWalEntry(WAL_UPDATE, query.tableName, record->toByteArray());
    }

    result.setSuccess(QString("Updated %1 rows").arg(records.size()));
    result.affectedRows = records.size();

    return true;
}

/**
 * @brief 执行DELETE操作
 */
bool SqlExecutor::executeDelete(const SqlQuery& query, SqlResult& result)
{
    // 查找表
    MemoryTable* table = findTable(query.tableName);
    if (table == NULL)
    {
        result.setError(ERR_SQL_TABLE_NOT_FOUND,
                        QString("Table not found: %1").arg(query.tableName));
        return false;
    }

    // 扫描要删除的记录
    QList<Record*> records = table->scanRecords(query.whereClause);

    if (records.isEmpty())
    {
        result.setSuccess("No rows deleted");
        result.affectedRows = 0;
        return true;
    }

    // 1. 先保存要删除的记录数据（用于回滚）
    QList<QByteArray> deletedRecordsData;
    for (int i = 0; i < records.size(); ++i)
    {
        deletedRecordsData.append(records.at(i)->toByteArray());
    }

    // 2. 删除记录
    int deletedCount = 0;
    for (int i = 0; i < records.size(); ++i)
    {
        Record* record = records.at(i);
        if (table->deleteRecordById(record->getId()))
        {
            // 写入WAL
            writeWalEntry(WAL_DELETE, query.tableName, deletedRecordsData.at(i));

            ++deletedCount;
        }
    }

    result.setSuccess(QString("Deleted %1 rows").arg(deletedCount));
    result.affectedRows = deletedCount;

    return true;
}

/**
 * @brief 执行CREATE TABLE操作
 */
bool SqlExecutor::executeCreate(const SqlQuery& query, SqlResult& result)
{
    // 检查表是否已存在
    if (m_tables.contains(query.tableName))
    {
        result.setError(ERR_SQL_TABLE_EXISTS, 
                        QString("Table already exists: %1").arg(query.tableName));
        return false;
    }
    
    // 1. 创建内存表（内存库是主）
    MemoryTable* table = new MemoryTable(query.tableName, this);
    m_tables.insert(query.tableName, table);
    
    // 2. 写入WAL（列定义序列化为逗号分隔字符串）
    QByteArray colData = query.columns.join(",").toUtf8();
    writeWalEntry(WAL_CREATE, query.tableName, colData);
    
    result.setSuccess(QString("Table created: %1").arg(query.tableName));
    result.affectedRows = 0;
    
    LOG_INFO(QString("创建表: %1, 列: %2")
              .arg(query.tableName)
              .arg(query.columns.join(",")));
    
    return true;
}

/**
 * @brief 执行DROP TABLE操作
 */
bool SqlExecutor::executeDrop(const SqlQuery& query, SqlResult& result)
{
    // 检查表是否存在
    if (!m_tables.contains(query.tableName))
    {
        result.setError(ERR_SQL_TABLE_NOT_FOUND,
                        QString("Table not found: %1").arg(query.tableName));
        return false;
    }

    // 1. 先保存表元数据和所有记录数据（用于回滚）
    MemoryTable* table = m_tables.value(query.tableName);
    QMap<QString, QString> colTypeMap = table->getColumnTypes();

    // 保存所有记录数据（toByteArray 是值拷贝，不受后续 delete table 影响）
    QList<Record*> allRecords = table->getAllRecords();
    QList<QByteArray> allRecordsData;
    for (int i = 0; i < allRecords.size(); ++i)
    {
        allRecordsData.append(allRecords.at(i)->toByteArray());
    }

    // 列定义（用于 WAL 回滚时重建表）
    QStringList colDefs;
    QMapIterator<QString, QString> tit(colTypeMap);
    while (tit.hasNext())
    {
        tit.next();
        colDefs.append(QString("%1:%2").arg(tit.key()).arg(tit.value()));
    }
    QByteArray colData = colDefs.join(",").toUtf8();

    // 2. 删除内存表
    m_tables.remove(query.tableName);
    delete table;

    // 3. 写入 WAL
    writeWalEntry(WAL_DROP, query.tableName, QByteArray());

    result.setSuccess(QString("Table dropped: %1").arg(query.tableName));
    result.affectedRows = 0;

    LOG_INFO(QString("删除表: %1").arg(query.tableName));

    return true;
}

/**
 * @brief 执行SHOW TABLES操作
 */
bool SqlExecutor::executeShow(const SqlQuery& query, SqlResult& result)
{
    Q_UNUSED(query);
    
    // 列出所有表
    QStringList tableNames = m_tables.keys();
    
    result.rows.clear();
    for (int i = 0; i < tableNames.size(); ++i)
    {
        QVariantMap row;
        row.insert("Table", QVariant(tableNames.at(i)));
        result.rows.append(row);
    }
    
    result.setSuccess(QString("Found %1 tables").arg(tableNames.size()));
    result.affectedRows = tableNames.size();
    
    return true;
}

/**
 * @brief 查找内存表
 */
MemoryTable* SqlExecutor::findTable(const QString& tableName) const
{
    if (m_tables.contains(tableName))
    {
        return m_tables.value(tableName);
    }
    
    return NULL;
}

/**
 * @brief 构建记录
 */
Record* SqlExecutor::buildRecord(const SqlQuery& query) const
{
    Record* record = new Record();
    
    // 设置字段
    for (int i = 0; i < query.columns.size() && i < query.values.size(); ++i)
    {
        record->setField(query.columns.at(i), query.values.at(i));
    }
    
    return record;
}

// ========== 管道协议命令执行 ==========

namespace {

QString fieldsToWhereClause(const QVariantMap& fields)
{
    QStringList parts;
    QMapIterator<QString, QVariant> it(fields);
    while (it.hasNext())
    {
        it.next();
        parts.append(QString("%1=%2").arg(it.key()).arg(it.value().toString()));
    }
    return parts.join(" AND ");
}

QString formatRecordLine(Record* record)
{
    QStringList fieldParts;
    if (!record->getId().isEmpty())
    {
        fieldParts.append(QString("id=%1").arg(record->getId()));
    }

    QVariantMap recordFields = record->getFields();
    QMapIterator<QString, QVariant> it(recordFields);
    while (it.hasNext())
    {
        it.next();
        fieldParts.append(QString("%1=%2").arg(it.key()).arg(it.value().toString()));
    }
    return fieldParts.join("|");
}

QString formatRecordsResponse(const QList<Record*>& records)
{
    QString response = QString("+ROWS|%1").arg(records.size());
    for (int i = 0; i < records.size(); ++i)
    {
        response += QString("\n|%1").arg(formatRecordLine(records.at(i)));
    }
    response += "\n+END";
    return response;
}

Record* buildRecordFromFields(const QVariantMap& fields,
                              MemoryTable* table,
                              QString& error)
{
    Record* record = new Record();
    QMapIterator<QString, QVariant> it(fields);
    while (it.hasNext())
    {
        it.next();
        QString col = it.key();
        QString val = it.value().toString();

        if (col.compare("id", Qt::CaseInsensitive) == 0)
        {
            record->setId(val);
            continue;
        }

        if (table != NULL)
        {
            QString validateErr;
            if (!table->validateValue(col, val, validateErr))
            {
                error = validateErr;
                LOG_WARN(QString("字段类型校验失败: 表=%1, %2")
                         .arg(table->getTableName()).arg(validateErr));
                delete record;
                return NULL;
            }
        }
        record->setField(col, val);
    }
    return record;
}

} // namespace

/**
 * @brief 执行管道协议命令
 */
bool SqlExecutor::executeCommand(int cmd,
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
                                 QString& response)
{
    if (isWriteProtoCommand(cmd) && rejectWrite(response))
    {
        return false;
    }

    switch (cmd)
    {
    // ===== DDL =====
    case PCMD_CREATE:
    {
        if (m_tables.contains(tableName))
        {
            response = QString("-ERR|409|Table already exists: %1").arg(tableName);
            return false;
        }

        // === 第一步：构建列定义 ===
        QStringList filteredColumns;
        QStringList filteredTypes;
        for (int i = 0; i < createColumns.size(); ++i)
        {
            QString col = createColumns.at(i);
            if (col.compare("id", Qt::CaseInsensitive) == 0)
            {
                LOG_DEBUG(QString("PCMD_CREATE: 跳过用户指定的 id 列（系统自动生成）: %1").arg(col));
                continue;
            }
            filteredColumns.append(col);
        }
        for (int i = 0; i < filteredColumns.size(); ++i)
        {
            filteredTypes.append((i < createTypes.size()) ? createTypes.at(i) : QString("STRING"));
        }

        QStringList finalColumns;
        QStringList finalTypes;
        finalColumns.append("id");
        finalTypes.append("STRING:256");
        finalColumns += filteredColumns;
        finalTypes += filteredTypes;

        // === 第二步：创建内存表 ===
        MemoryTable* table = new MemoryTable(tableName, this);
        m_tables.insert(tableName, table);

        QMap<QString, QString> colTypeMap;
        for (int i = 0; i < finalColumns.size(); ++i)
        {
            QString type = (i < finalTypes.size()) ? finalTypes.at(i) : QString("STRING");
            colTypeMap.insert(finalColumns.at(i), type);
        }
        table->setColumnTypes(colTypeMap);

        // === 第三步：写入 WAL ===
        QStringList colDefs;
        for (int i = 0; i < finalColumns.size(); ++i)
        {
            QString type = (i < finalTypes.size()) ? finalTypes.at(i) : QString("STRING");
            colDefs.append(QString("%1:%2").arg(finalColumns.at(i)).arg(type));
        }
        QByteArray colData = colDefs.join(",").toUtf8();
        writeWalEntry(WAL_CREATE, tableName, colData);

        response = QString("+OK|Table created: %1 (%2 columns)")
                   .arg(tableName).arg(filteredColumns.size());
        LOG_INFO(QString("CREATE %1: 创建了 %2 列").arg(tableName).arg(filteredColumns.size()));
        return true;
    }

    case PCMD_SET_PK:
    {
        MemoryTable* table = findTable(tableName);
        if (table == NULL)
        {
            response = QString("-ERR|404|Table not found: %1").arg(tableName);
            return false;
        }
        if (pkColumn.isEmpty())
        {
            response = "-ERR|400|Primary key column is empty";
            return false;
        }

        table->setPrimaryKey(pkColumn);
        writeWalEntry(WAL_SET_PK, tableName, pkColumn.toUtf8());
        response = QString("+OK|Primary key set: %1.%2").arg(tableName).arg(pkColumn);
        return true;
    }

    case PCMD_CREATE_INDEX:
    {
        MemoryTable* table = findTable(tableName);
        if (table == NULL)
        {
            response = QString("-ERR|404|Table not found: %1").arg(tableName);
            return false;
        }
        if (indexColumn.isEmpty())
        {
            response = "-ERR|400|Index column is empty";
            return false;
        }
        if (!table->createIndex(indexColumn))
        {
            response = QString("-ERR|409|Index already exists: %1.%2")
                       .arg(tableName).arg(indexColumn);
            return false;
        }

        writeWalEntry(WAL_CREATE_INDEX, tableName, indexColumn.toUtf8());
        response = QString("+OK|Index created: %1.%2").arg(tableName).arg(indexColumn);
        return true;
    }

    case PCMD_INSERT:
    {
        MemoryTable* table = findTable(tableName);
        if (table == NULL)
        {
            response = QString("-ERR|404|Table not found: %1").arg(tableName);
            return false;
        }

        QString buildError;
        Record* record = buildRecordFromFields(fields, table, buildError);
        if (record == NULL)
        {
            LOG_WARN(QString("INSERT 拒绝 [%1]: %2").arg(tableName).arg(buildError));
            response = QString("-ERR|400|%1").arg(buildError);
            return false;
        }

        if (!table->insertRecord(record))
        {
            delete record;
            LOG_WARN(QString("INSERT 失败 [%1]: duplicate ID?").arg(tableName));
            response = "-ERR|409|Insert failed (duplicate ID?)";
            return false;
        }

        writeWalEntry(WAL_INSERT, tableName, record->toByteArray());
        response = "+OK|Inserted 1 row";
        return true;
    }

    case PCMD_UPDATE_OR_INSERT:
    {
        MemoryTable* table = findTable(tableName);
        if (table == NULL)
        {
            response = QString("-ERR|404|Table not found: %1").arg(tableName);
            return false;
        }

        QString buildError;
        Record* record = buildRecordFromFields(fields, table, buildError);
        if (record == NULL)
        {
            LOG_WARN(QString("UPDATE_OR_INSERT 拒绝 [%1]: %2").arg(tableName).arg(buildError));
            response = QString("-ERR|400|%1").arg(buildError);
            return false;
        }

        // GUI 常用：按内部 id 更新已有行
        if (!record->getId().isEmpty())
        {
            Record* existing = table->findRecordById(record->getId());
            if (existing != NULL)
            {
                QMapIterator<QString, QVariant> fit(fields);
                while (fit.hasNext())
                {
                    fit.next();
                    QString col = fit.key();
                    if (col.compare("id", Qt::CaseInsensitive) == 0)
                    {
                        continue;
                    }
                    QString val = fit.value().toString();
                    QString validateErr;
                    if (!table->validateValue(col, val, validateErr))
                    {
                        delete record;
                        LOG_WARN(QString("UPDATE 拒绝 [%1]: %2").arg(tableName).arg(validateErr));
                        response = QString("-ERR|400|%1").arg(validateErr);
                        return false;
                    }
                    existing->setField(col, val);
                }
                delete record;
                writeWalEntry(WAL_UPDATE, tableName, existing->toByteArray());
                response = "+OK|Updated 1 row";
                return true;
            }

            if (!table->insertRecord(record))
            {
                delete record;
                response = "-ERR|409|Insert failed (duplicate ID?)";
                return false;
            }
            writeWalEntry(WAL_INSERT, tableName, record->toByteArray());
            response = "+OK|Inserted 1 row";
            return true;
        }

        QString pk = table->getPrimaryKey();
        if (pk.isEmpty())
        {
            delete record;
            response = "-ERR|400|Primary key not set, use SET_PK first";
            return false;
        }

        bool inserted = table->upsertRecord(record, pk);
        writeWalEntry(inserted ? WAL_INSERT : WAL_UPDATE,
                      tableName,
                      record->toByteArray());
        response = inserted ? "+OK|Inserted 1 row" : "+OK|Updated 1 row";
        return true;
    }

    case PCMD_DELETE:
    {
        MemoryTable* table = findTable(tableName);
        if (table == NULL)
        {
            response = QString("-ERR|404|Table not found: %1").arg(tableName);
            return false;
        }

        QString id = fields.value("id").toString();
        if (!id.isEmpty())
        {
            Record* record = table->findRecordById(id);
            if (record == NULL)
            {
                response = "+OK|Deleted 0 rows";
                return true;
            }

            QByteArray recordData = record->toByteArray();
            if (!table->deleteRecordById(id))
            {
                response = "-ERR|500|Delete failed";
                return false;
            }
            writeWalEntry(WAL_DELETE, tableName, recordData);
            response = "+OK|Deleted 1 row";
            return true;
        }

        QString whereClause = fieldsToWhereClause(fields);
        QList<Record*> records = table->scanRecords(whereClause);
        int deletedCount = 0;
        for (int i = 0; i < records.size(); ++i)
        {
            Record* record = records.at(i);
            QByteArray recordData = record->toByteArray();
            if (table->deleteRecordById(record->getId()))
            {
                writeWalEntry(WAL_DELETE, tableName, recordData);
                ++deletedCount;
            }
        }

        response = QString("+OK|Deleted %1 row%2")
                   .arg(deletedCount)
                   .arg(deletedCount == 1 ? "" : "s");
        return true;
    }

    case PCMD_DELETE_RANGE:
    {
        MemoryTable* table = findTable(tableName);
        if (table == NULL)
        {
            response = QString("-ERR|404|Table not found: %1").arg(tableName);
            return false;
        }

        QList<Record*> records = table->scanRecordsRange(rangeColumn, rangeFrom, rangeTo);
        int deletedCount = 0;
        for (int i = 0; i < records.size(); ++i)
        {
            Record* record = records.at(i);
            QByteArray recordData = record->toByteArray();
            if (table->deleteRecordById(record->getId()))
            {
                writeWalEntry(WAL_DELETE, tableName, recordData);
                ++deletedCount;
            }
        }

        response = QString("+OK|Deleted %1 row%2")
                   .arg(deletedCount)
                   .arg(deletedCount == 1 ? "" : "s");
        return true;
    }

    case PCMD_DELETE_IN:
    {
        MemoryTable* table = findTable(tableName);
        if (table == NULL)
        {
            response = QString("-ERR|404|Table not found: %1").arg(tableName);
            return false;
        }

        QList<Record*> records = table->scanRecordsIn(rangeColumn, inValues);
        int deletedCount = 0;
        for (int i = 0; i < records.size(); ++i)
        {
            Record* record = records.at(i);
            QByteArray recordData = record->toByteArray();
            if (table->deleteRecordById(record->getId()))
            {
                writeWalEntry(WAL_DELETE, tableName, recordData);
                ++deletedCount;
            }
        }

        response = QString("+OK|Deleted %1 row%2")
                   .arg(deletedCount)
                   .arg(deletedCount == 1 ? "" : "s");
        return true;
    }

    case PCMD_SELECT:
    {
        MemoryTable* table = findTable(tableName);
        if (table == NULL)
        {
            response = QString("-ERR|404|Table not found: %1").arg(tableName);
            return false;
        }

        QList<Record*> records = table->scanRecords(fieldsToWhereClause(fields));
        response = formatRecordsResponse(records);
        return true;
    }

    case PCMD_SELECT_RANGE:
    {
        MemoryTable* table = findTable(tableName);
        if (table == NULL)
        {
            response = QString("-ERR|404|Table not found: %1").arg(tableName);
            return false;
        }

        QList<Record*> records = table->scanRecordsRange(rangeColumn, rangeFrom, rangeTo);
        response = formatRecordsResponse(records);
        return true;
    }

    case PCMD_SELECT_IN:
    {
        MemoryTable* table = findTable(tableName);
        if (table == NULL)
        {
            response = QString("-ERR|404|Table not found: %1").arg(tableName);
            return false;
        }

        QList<Record*> records = table->scanRecordsIn(rangeColumn, inValues);
        response = formatRecordsResponse(records);
        return true;
    }

    case PCMD_SELECT_ALL:
    {
        MemoryTable* table = findTable(tableName);
        if (table == NULL)
        {
            response = QString("-ERR|404|Table not found: %1").arg(tableName);
            return false;
        }

        response = formatRecordsResponse(table->getAllRecords());
        return true;
    }

    case PCMD_DROP:
    {
        if (!m_tables.contains(tableName))
        {
            response = QString("-ERR|404|Table not found: %1").arg(tableName);
            return false;
        }

        MemoryTable* table = m_tables.value(tableName);
        m_tables.remove(tableName);
        delete table;
        writeWalEntry(WAL_DROP, tableName, QByteArray());
        response = QString("+OK|Table dropped: %1").arg(tableName);
        return true;
    }

    case PCMD_SHOW_TABLES:
    {
        QStringList tableNames = m_tables.keys();
        QList<Record*> pseudoRows;
        for (int i = 0; i < tableNames.size(); ++i)
        {
            Record* row = new Record();
            row->setField("table", tableNames.at(i));
            pseudoRows.append(row);
        }

        response = formatRecordsResponse(pseudoRows);
        for (int i = 0; i < pseudoRows.size(); ++i)
        {
            delete pseudoRows.at(i);
        }
        return true;
    }

    case PCMD_LOAD_FROM_DB:
        return loadTableFromDb(m_dbConnector, tableName, response);

    case PCMD_DESC:
    {
        MemoryTable* table = findTable(tableName);
        if (table == NULL)
        {
            response = QString("-ERR|404|Table not found: %1").arg(tableName);
            return false;
        }

        QMap<QString, QString> colTypes = table->getColumnTypes();
        QList<Record*> pseudoRows;
        QMapIterator<QString, QString> colIt(colTypes);
        while (colIt.hasNext())
        {
            colIt.next();
            Record* row = new Record();
            row->setField("col", colIt.key());
            row->setField("type", colIt.value());
            pseudoRows.append(row);
        }

        response = formatRecordsResponse(pseudoRows);
        for (int i = 0; i < pseudoRows.size(); ++i)
        {
            delete pseudoRows.at(i);
        }
        return true;
    }

    case PCMD_UPDATE:
        return executeUpdateCommand(tableName, setFields, fields, response);

    default:
        response = "-ERR|400|Unknown or unsupported command";
        return false;
    }
}

bool SqlExecutor::executeUpdateCommand(const QString& tableName,
                                       const QVariantMap& setFields,
                                       const QVariantMap& whereFields,
                                       QString& response)
{
    MemoryTable* table = findTable(tableName);
    if (table == NULL)
    {
        response = QString("-ERR|404|Table not found: %1").arg(tableName);
        return false;
    }

    if (setFields.isEmpty())
    {
        response = "-ERR|400|SET fields is empty";
        return false;
    }

    QString whereClause = fieldsToWhereClause(whereFields);
    QList<Record*> records;
    if (whereClause.isEmpty())
    {
        records = table->getAllRecords();
    }
    else
    {
        records = table->scanRecords(whereClause);
    }

    if (records.isEmpty())
    {
        response = "+OK|Updated 0 rows";
        return true;
    }

    int updatedCount = 0;
    for (int i = 0; i < records.size(); ++i)
    {
        Record* record = records.at(i);
        QMapIterator<QString, QVariant> it(setFields);
        while (it.hasNext())
        {
            it.next();
            QString val = it.value().toString();
            QString validateErr;
            if (!table->validateValue(it.key(), val, validateErr))
            {
                response = QString("-ERR|400|%1").arg(validateErr);
                return false;
            }
            record->setField(it.key(), val);
        }

        writeWalEntry(WAL_UPDATE, tableName, record->toByteArray());
        ++updatedCount;
    }

    response = QString("+OK|Updated %1 row%2")
               .arg(updatedCount)
               .arg(updatedCount == 1 ? "" : "s");
    return true;
}

// ===== 商用库恢复 =====

/**
 * @brief 设置商用库连接器
 */
void SqlExecutor::setDbConnector(DbConnector* connector)
{
    m_dbConnector = connector;
}

void SqlExecutor::setWalSyncer(WalSyncer* syncer)
{
    m_walSyncer = syncer;
}


/**
 * @brief 获取当前内存表数量
 */
int SqlExecutor::getTableCount() const
{
    return m_tables.size();
}

/**
 * @brief 从商用库恢复所有表（P1: WAL为空时自动调用）
 */
int SqlExecutor::recoverFromCommercialDb(DbConnector* connector)
{
    if (connector == NULL)
    {
        return 0;
    }

    QStringList tables;
    if (!connector->listTables(tables) || tables.isEmpty())
    {
        LOG_INFO("SqlExecutor: 商用库无表，无需恢复");
        return 0;
    }

    int recovered = 0;
    for (int i = 0; i < tables.size(); ++i)
    {
        QString tableName = tables.at(i);
        QString response;
        if (loadTableFromDb(connector, tableName, response, false))
        {
            ++recovered;
        }
    }

    LOG_INFO(QString("SqlExecutor: 从商用库恢复了 %1 张表").arg(recovered));
    return recovered;
}

/**
 * @brief 从商用库加载指定表（P2: LOAD_FROM_DB 命令）
 */
bool SqlExecutor::loadTableFromDb(DbConnector* connector,
                                   const QString& tableName,
                                   QString& response,
                                   bool requireWalSynced)
{
    if (connector == NULL)
    {
        response = "-ERR|500|Commercial DB not connected";
        return false;
    }

    if (requireWalSynced && m_walWriter != NULL)
    {
        if (m_walSyncer == NULL)
        {
            response = "-ERR|503|WAL syncer not available";
            LOG_ERROR("LOAD_FROM_DB: WAL syncer not set");
            return false;
        }
        if (!m_walSyncer->isFullySynced())
        {
            int pending = m_walSyncer->getPendingCount();
            response = QString("-ERR|409|WAL not fully synced to commercial DB (%1 pending)")
                           .arg(pending);
            LOG_ERROR(QString("LOAD_FROM_DB rejected: %1 WAL entries pending sync")
                      .arg(pending));
            return false;
        }
    }

    // 获取列名
    QStringList columns;
    if (!connector->getColumnNames(tableName, columns))
    {
        response = QString("-ERR|500|获取列名失败: %1").arg(tableName);
        return false;
    }

    // 去掉 id 列（内部字段），但保留用户列
    QStringList userColumns;
    for (int i = 0; i < columns.size(); ++i)
    {
        QString col = columns.at(i);
        if (col.toUpper() != "ID")
        {
            userColumns.append(col);
        }
    }

    // 如果内存表已存在，先删掉
    if (m_tables.contains(tableName))
    {
        MemoryTable* old = m_tables.value(tableName);
        m_tables.remove(tableName);
        delete old;
    }

    // 创建内存表
    MemoryTable* table = new MemoryTable(tableName, this);
    m_tables.insert(tableName, table);

    // 设置列类型（从商用库恢复时暂用默认 STRING:256）
    QMap<QString, QString> colTypes;
    for (int i = 0; i < userColumns.size(); ++i)
    {
        colTypes.insert(userColumns.at(i), QString("STRING:256"));
    }
    table->setColumnTypes(colTypes);

    // 写入WAL CREATE（列名编码）
    QByteArray colData = userColumns.join(",").toUtf8();
    writeWalEntry(WAL_CREATE, tableName, colData);

    // 获取所有行
    QList<QVariantMap> rows;
    if (!connector->fetchAllRows(tableName, columns, rows))
    {
        response = QString("-ERR|500|拉取数据失败: %1").arg(tableName);
        return false;
    }

    // 插入每行到内存
    int loadedCount = 0;
    for (int i = 0; i < rows.size(); ++i)
    {
        const QVariantMap& row = rows.at(i);
        Record* record = new Record();

        for (int j = 0; j < columns.size(); ++j)
        {
            QString col = columns.at(j);
            QVariant val = row.value(col);
            if (col.toUpper() == "ID")
            {
                record->setId(val.toString());
            }
            else
            {
                record->setField(col, val.toString());
            }
        }

        if (table->insertRecord(record))
        {
            writeWalEntry(WAL_INSERT, tableName, record->toByteArray());
            ++loadedCount;
        }
        else
        {
            // ID冲突 → 尝试update
            if (table->updateRecord(record))
            {
                writeWalEntry(WAL_UPDATE, tableName, record->toByteArray());
                ++loadedCount;
            }
            else
            {
                delete record;
            }
        }
    }

    response = QString("+OK|Loaded %1 rows from DB: %2 (%3 columns)")
               .arg(loadedCount).arg(tableName).arg(userColumns.size());
    LOG_INFO(QString("从商用库加载: %1, %2 行").arg(tableName).arg(loadedCount));
    return true;
}
