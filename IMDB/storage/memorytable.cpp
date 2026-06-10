/**
 * @file memorytable.cpp
 * @brief 内存表类实现
 * @author Alex (Engineer)
 * @date 2024
 */

#include "memorytable.h"
#include "common/logger.h"
#include <QRegExp>
#include "common/mutex.h"
#include "common/utils.h"
#include <QRegExp>
#include <QSet>
#include <QUuid>

/**
 * @brief 构造函数
 */
MemoryTable::MemoryTable(const QString& tableName, QObject* parent)
    : QObject(parent)
    , m_tableName(tableName)
{
}

/**
 * @brief 析构函数
 */
MemoryTable::~MemoryTable()
{
    // 删除所有记录
    QHashIterator<QString, Record*> recordIt(m_records);
    while (recordIt.hasNext())
    {
        recordIt.next();
        delete recordIt.value();
    }
    m_records.clear();
    
    // 删除所有索引
    QHashIterator<QString, Index*> indexIt(m_indexes);
    while (indexIt.hasNext())
    {
        indexIt.next();
        delete indexIt.value();
    }
    m_indexes.clear();
}

/**
 * @brief 获取表名
 */
QString MemoryTable::getTableName() const
{
    return m_tableName;
}

/**
 * @brief 插入记录
 */
bool MemoryTable::insertRecord(Record* record)
{
    if (record == NULL)
    {
        return false;
    }
    
    Mutex locker(&m_mutex);
    Q_UNUSED(locker);
    
    QString recordId = record->getId();
    
    // 检查记录ID是否已存在
    if (m_records.contains(recordId))
    {
        return false;
    }
    
    // 添加到记录映射表
    m_records.insert(recordId, record);
    
    // 更新索引
    updateIndexes(record);
    
    return true;
}

/**
 * @brief 根据ID查询记录
 */
Record* MemoryTable::findRecordById(const QString& recordId) const
{
    Mutex locker(&m_mutex);
    Q_UNUSED(locker);
    
    if (m_records.contains(recordId))
    {
        return m_records.value(recordId);
    }
    
    return NULL;
}

/**
 * @brief 根据索引查询记录
 */
QList<Record*> MemoryTable::findRecordsByIndex(const QString& column, const QString& key) const
{
    Mutex locker(&m_mutex);
    Q_UNUSED(locker);
    
    QList<Record*> result;
    
    // 检查索引是否存在
    if (!m_indexes.contains(column))
    {
        return result;
    }
    
    // 使用索引查找
    Index* index = m_indexes.value(column);
    QStringList recordIds = index->find(key);
    
    // 根据ID获取记录
    for (int i = 0; i < recordIds.size(); ++i)
    {
        QString recordId = recordIds.at(i);
        if (m_records.contains(recordId))
        {
            result.append(m_records.value(recordId));
        }
    }
    
    return result;
}

/**
 * @brief 更新记录
 */
bool MemoryTable::updateRecord(Record* record)
{
    if (record == NULL)
    {
        return false;
    }
    
    Mutex locker(&m_mutex);
    Q_UNUSED(locker);
    
    QString recordId = record->getId();
    
    // 检查记录是否存在
    if (!m_records.contains(recordId))
    {
        return false;
    }
    
    // 删除旧记录
    Record* oldRecord = m_records.value(recordId);
    removeFromIndexes(oldRecord);
    delete oldRecord;
    
    // 添加新记录
    m_records.insert(recordId, record);
    
    // 更新索引
    updateIndexes(record);

    return true;
}

/**
 * @brief Upsert（存在则更新，否则插入）
 */
bool MemoryTable::upsertRecord(Record* record, const QString& pkColumn)
{
    if (record == NULL || pkColumn.isEmpty())
    {
        return false;
    }

    Mutex locker(&m_mutex);
    Q_UNUSED(locker);

    QVariant pkValue = record->getField(pkColumn);
    if (!pkValue.isValid())
    {
        return false;
    }
    QString pkStr = pkValue.toString();

    // 在索引中查找主键值
    if (m_indexes.contains(pkColumn))
    {
        QStringList ids = m_indexes.value(pkColumn)->find(pkStr);
        for (int i = 0; i < ids.size(); ++i)
        {
            if (m_records.contains(ids.at(i)))
            {
                Record* existing = m_records.value(ids.at(i));
                record->setId(existing->getId());
                removeFromIndexes(existing);
                delete existing;
                m_records.insert(record->getId(), record);
                updateIndexes(record);
                return false;
            }
        }
    }
    else
    {
        // 全表扫描查找
        QHashIterator<QString, Record*> it(m_records);
        while (it.hasNext())
        {
            it.next();
            Record* existing = it.value();
            QVariant existingPk = existing->getField(pkColumn);
            if (existingPk.isValid() && existingPk.toString() == pkStr)
            {
                record->setId(existing->getId());
                removeFromIndexes(existing);
                delete existing;
                m_records.insert(record->getId(), record);
                updateIndexes(record);
                return false;
            }
        }
    }

    // 不存在 → 插入
    m_records.insert(record->getId(), record);
    updateIndexes(record);
    return true;
}

/**
 * @brief 设置主键列
 */
void MemoryTable::setPrimaryKey(const QString& column)
{
    Mutex locker(&m_mutex);
    Q_UNUSED(locker);
    m_pkColumn = column;
}

/**
 * @brief 获取主键列
 */
QString MemoryTable::getPrimaryKey() const
{
    Mutex locker(&m_mutex);
    Q_UNUSED(locker);
    return m_pkColumn;
}

/**
 * @brief 设置列类型
 */
void MemoryTable::setColumnTypes(const QMap<QString, QString>& types)
{
    Mutex locker(&m_mutex);
    Q_UNUSED(locker);
    m_columnTypes = types;
}

QMap<QString, QString> MemoryTable::getColumnTypes() const
{
    Mutex locker(&m_mutex);
    Q_UNUSED(locker);
    return m_columnTypes;
}

/**
 * @brief 校验值是否符合列类型
 */
bool MemoryTable::validateValue(const QString& column, const QString& value, QString& error) const
{
    Mutex locker(&m_mutex);
    Q_UNUSED(locker);

    if (!m_columnTypes.contains(column))
    {
        return true;  // 没有类型声明，不校验
    }

    QString typeStr = m_columnTypes.value(column).toUpper();
    // 解析类型和可选长度：STRING:64 → baseType=STRING, typeLen=64
    int colonPos = typeStr.indexOf(':');
    QString baseType = (colonPos != -1) ? typeStr.left(colonPos) : typeStr;
    int typeLen = 0;
    if (colonPos != -1)
    {
        bool ok = false;
        typeLen = typeStr.mid(colonPos + 1).toInt(&ok);
        if (!ok) typeLen = 0;
    }

    if (baseType == "STRING" || baseType == "TEXT")
    {
        // STRING 无长度默认 256
        if (typeLen <= 0) typeLen = 256;
        if (value.length() > typeLen)
        {
            error = QString("列 %1 超过最大长度 %2, 当前长度 %3: '%4'")
                    .arg(column).arg(typeLen).arg(value.length())
                    .arg(value.length() > 50 ? value.left(50) + "..." : value);
            return false;
        }
        return true;
    }

    if (baseType == "INT" || baseType == "INTEGER")
    {
        QString trimmed = value.trimmed();
        static QRegExp intRx("^[+-]?\\d+$");
        if (!intRx.exactMatch(trimmed))
        {
            error = QString("列 %1 需要整数类型, 但收到: '%2'").arg(column).arg(value);
            return false;
        }
        return true;
    }

    if (baseType == "FLOAT" || baseType == "DOUBLE")
    {
        QString trimmed = value.trimmed();
        static QRegExp floatRx("^[+-]?(?:\\d+(?:\\.\\d*)?|\\.\\d+)(?:[eE][+-]?\\d+)?$");
        if (!floatRx.exactMatch(trimmed))
        {
            error = QString("列 %1 需要浮点数类型, 但收到: '%2'").arg(column).arg(value);
            return false;
        }
        return true;
    }

    if (baseType == "TIMESTAMP")
    {
        // 简单校验：必须有日期格式特征
        if (value.length() < 10 || !value.contains('-'))
        {
            error = QString("列 %1 需要时间戳类型, 但收到: '%2'").arg(column).arg(value);
            return false;
        }
        return true;
    }

    return true;  // 未知类型不校验
}

/**
 * @brief 范围扫描
 */
QList<Record*> MemoryTable::scanRecordsRange(const QString& column,
                                               const QString& fromValue,
                                               const QString& toValue) const
{
    Mutex locker(&m_mutex);
    Q_UNUSED(locker);

    QList<Record*> result;
    QHashIterator<QString, Record*> it(m_records);
    while (it.hasNext())
    {
        it.next();
        Record* record = it.value();
        QVariant val = record->getField(column);
        if (val.isValid())
        {
            QString strVal = val.toString();
            if (strVal >= fromValue && strVal <= toValue)
            {
                result.append(record);
            }
        }
    }
    return result;
}

/**
 * @brief 范围删除
 */
int MemoryTable::deleteRecordsRange(const QString& column,
                                      const QString& fromValue,
                                      const QString& toValue)
{
    Mutex locker(&m_mutex);
    Q_UNUSED(locker);

    QList<QString> toDelete;
    QHashIterator<QString, Record*> it(m_records);
    while (it.hasNext())
    {
        it.next();
        Record* record = it.value();
        QVariant val = record->getField(column);
        if (val.isValid())
        {
            QString strVal = val.toString();
            if (strVal >= fromValue && strVal <= toValue)
            {
                toDelete.append(it.key());
            }
        }
    }

    int deletedCount = 0;
    for (int i = 0; i < toDelete.size(); ++i)
    {
        QString id = toDelete.at(i);
        if (m_records.contains(id))
        {
            Record* record = m_records.value(id);
            removeFromIndexes(record);
            m_records.remove(id);
            delete record;
            ++deletedCount;
        }
    }

    return deletedCount;
}

/**
 * @brief 根据ID删除记录
 */
bool MemoryTable::deleteRecordById(const QString& recordId)
{
    Mutex locker(&m_mutex);
    Q_UNUSED(locker);
    
    // 检查记录是否存在
    if (!m_records.contains(recordId))
    {
        return false;
    }
    
    // 删除记录
    Record* record = m_records.value(recordId);
    removeFromIndexes(record);
    
    m_records.remove(recordId);
    delete record;
    
    return true;
}

/**
 * @brief 全表扫描
 */
QList<Record*> MemoryTable::scanRecords(const QString& whereClause) const
{
    Mutex locker(&m_mutex);
    Q_UNUSED(locker);
    
    QList<Record*> result;
    
    // 解析WHERE子句
    QHash<QString, QString> conditions = parseWhereClause(whereClause);
    
    // 遍历所有记录
    QHashIterator<QString, Record*> it(m_records);
    while (it.hasNext())
    {
        it.next();
        Record* record = it.value();
        
        // 检查条件
        bool match = true;
        QHashIterator<QString, QString> condIt(conditions);
        while (condIt.hasNext())
        {
            condIt.next();
            QString column = condIt.key();
            QString expectedValue = condIt.value();
            
            QVariant actualValue = record->getField(column);
            if (actualValue.toString() != expectedValue)
            {
                match = false;
                break;
            }
        }
        
        if (match)
        {
            result.append(record);
        }
    }
    
    return result;
}

/**
 * @brief 获取所有记录
 */
QList<Record*> MemoryTable::getAllRecords() const
{
    Mutex locker(&m_mutex);
    Q_UNUSED(locker);
    
    return m_records.values();
}

/**
 * @brief 获取记录数量
 */
int MemoryTable::getRecordCount() const
{
    Mutex locker(&m_mutex);
    Q_UNUSED(locker);
    
    return m_records.size();
}

/**
 * @brief 创建索引
 */
bool MemoryTable::createIndex(const QString& column)
{
    Mutex locker(&m_mutex);
    Q_UNUSED(locker);
    
    // 检查索引是否已存在
    if (m_indexes.contains(column))
    {
        return false;
    }
    
    // 创建索引
    Index* index = new Index(column);
    m_indexes.insert(column, index);
    
    // 为已有记录创建索引
    QHashIterator<QString, Record*> it(m_records);
    while (it.hasNext())
    {
        it.next();
        Record* record = it.value();
        QVariant value = record->getField(column);
        if (value.isValid())
        {
            index->insert(value.toString(), record->getId());
        }
    }
    
    return true;
}

/**
 * @brief 删除索引
 */
bool MemoryTable::dropIndex(const QString& column)
{
    Mutex locker(&m_mutex);
    Q_UNUSED(locker);
    
    // 检查索引是否存在
    if (!m_indexes.contains(column))
    {
        return false;
    }
    
    // 删除索引
    Index* index = m_indexes.value(column);
    m_indexes.remove(column);
    delete index;
    
    return true;
}

/**
 * @brief 检查索引是否存在
 */
bool MemoryTable::hasIndex(const QString& column) const
{
    Mutex locker(&m_mutex);
    Q_UNUSED(locker);
    
    return m_indexes.contains(column);
}

/**
 * @brief 获取所有索引列名
 */
QStringList MemoryTable::getIndexColumns() const
{
    Mutex locker(&m_mutex);
    Q_UNUSED(locker);
    
    return m_indexes.keys();
}

/**
 * @brief 清空表
 */
void MemoryTable::clear()
{
    Mutex locker(&m_mutex);
    Q_UNUSED(locker);
    
    // 删除所有记录
    QHashIterator<QString, Record*> recordIt(m_records);
    while (recordIt.hasNext())
    {
        recordIt.next();
        delete recordIt.value();
    }
    m_records.clear();
    
    // 清空所有索引
    QHashIterator<QString, Index*> indexIt(m_indexes);
    while (indexIt.hasNext())
    {
        indexIt.next();
        indexIt.value()->clear();
    }
}

/**
 * @brief 获取表大小
 */
qint64 MemoryTable::getSize() const
{
    Mutex locker(&m_mutex);
    Q_UNUSED(locker);
    
    qint64 size = 0;
    
    // 估算记录大小
    QHashIterator<QString, Record*> it(m_records);
    while (it.hasNext())
    {
        it.next();
        Record* record = it.value();
        QVariantMap fields = record->getFields();
        QMapIterator<QString, QVariant> fieldIt(fields);
        while (fieldIt.hasNext())
        {
            fieldIt.next();
            size += fieldIt.key().toUtf8().size();
            size += fieldIt.value().toByteArray().size();
        }
    }
    
    return size;
}

/**
 * @brief 更新索引
 */
void MemoryTable::updateIndexes(Record* record)
{
    if (record == NULL)
    {
        return;
    }
    
    QString recordId = record->getId();
    QStringList columns = record->getColumns();
    
    for (int i = 0; i < columns.size(); ++i)
    {
        QString column = columns.at(i);
        
        if (m_indexes.contains(column))
        {
            Index* index = m_indexes.value(column);
            QVariant value = record->getField(column);
            if (value.isValid())
            {
                index->insert(value.toString(), recordId);
            }
        }
    }
}

/**
 * @brief 从索引中删除记录
 */
void MemoryTable::removeFromIndexes(Record* record)
{
    if (record == NULL)
    {
        return;
    }
    
    QString recordId = record->getId();
    QStringList columns = record->getColumns();
    
    for (int i = 0; i < columns.size(); ++i)
    {
        QString column = columns.at(i);
        
        if (m_indexes.contains(column))
        {
            Index* index = m_indexes.value(column);
            QVariant value = record->getField(column);
            if (value.isValid())
            {
                index->remove(value.toString(), recordId);
            }
        }
    }
}

/**
 * @brief 解析WHERE子句（简化版）
 */
QHash<QString, QString> MemoryTable::parseWhereClause(const QString& whereClause) const
{
    QHash<QString, QString> conditions;
    
    if (whereClause.isEmpty())
    {
        return conditions;
    }
    
    // 简化的WHERE子句解析（仅支持 column=value 格式）
    // 实际应该支持更复杂的表达式
    QString clause = whereClause.trimmed();
    
    // 按 " AND " 分割
    QStringList andParts = clause.split(" AND ", QString::SkipEmptyParts);
    
    for (int i = 0; i < andParts.size(); ++i)
    {
        QString part = andParts.at(i).trimmed();
        
        // 查找 = 号
        int eqIndex = part.indexOf('=');
        if (eqIndex != -1)
        {
            QString column = part.left(eqIndex).trimmed();
            QString value = part.mid(eqIndex + 1).trimmed();
            
            // 去除引号
            if (value.startsWith('\'') && value.endsWith('\''))
            {
                value = value.mid(1, value.length() - 2);
            }
            
            conditions.insert(column, value);
        }
    }
    
    return conditions;
}

/**
 * @brief IN 集合扫描
 */
QList<Record*> MemoryTable::scanRecordsIn(const QString& column,
                                            const QStringList& values) const
{
    Mutex locker(&m_mutex);
    Q_UNUSED(locker);

    // 值列表 → Set 加速查找
    QSet<QString> valueSet;
    for (int i = 0; i < values.size(); ++i)
    {
        valueSet.insert(values.at(i));
    }

    QList<Record*> result;
    QHashIterator<QString, Record*> it(m_records);
    while (it.hasNext())
    {
        it.next();
        Record* record = it.value();
        QVariant val = record->getField(column);
        if (val.isValid() && valueSet.contains(val.toString()))
        {
            result.append(record);
        }
    }
    return result;
}

/**
 * @brief IN 集合删除
 */
int MemoryTable::deleteRecordsIn(const QString& column,
                                   const QStringList& values)
{
    Mutex locker(&m_mutex);
    Q_UNUSED(locker);

    QSet<QString> valueSet;
    for (int i = 0; i < values.size(); ++i)
    {
        valueSet.insert(values.at(i));
    }

    QList<QString> toDelete;
    QHashIterator<QString, Record*> it(m_records);
    while (it.hasNext())
    {
        it.next();
        Record* record = it.value();
        QVariant val = record->getField(column);
        if (val.isValid() && valueSet.contains(val.toString()))
        {
            toDelete.append(it.key());
        }
    }

    int deletedCount = 0;
    for (int i = 0; i < toDelete.size(); ++i)
    {
        QString id = toDelete.at(i);
        if (m_records.contains(id))
        {
            Record* record = m_records.value(id);
            removeFromIndexes(record);
            m_records.remove(id);
            delete record;
            ++deletedCount;
        }
    }

    return deletedCount;
}
