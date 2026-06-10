/**
 * @file dbconnector.cpp
 * @brief 数据库连接封装实现（支持 Oracle / 达梦 / MySQL）
 * @author Alex (Engineer)
 * @date 2024
 *
 * 数据库类型通过环境变量 RDBMS 决定：
 *   dmbase  -> 达梦 (QODBC 或 QDM)
 *   jcbase  -> MySQL (QMYSQL)
 *   其他/未设置 -> Oracle（默认）(QOCI 或 QODBC)
 *
 * 连接参数优先从配置文件 [Database] 段读取，也可通过 open() 参数传入。
 */

#include "dbconnector.h"
#include "common/logger.h"
#include <QSqlError>
#include <QSqlRecord>
#include <stdlib.h>  // getenv

/**
 * @brief 构造函数
 */
DbConnector::DbConnector(const QString& connectionName, QObject* parent)
    : QObject(parent)
    , m_connectionName(connectionName)
    , m_dbType(RDBMS_ORACLE)
    , m_port(0)
    , m_connParamsSaved(false)
{
    LOG_DEBUG(QString("DbConnector 创建: %1").arg(connectionName));
}

/**
 * @brief 析构函数
 */
DbConnector::~DbConnector()
{
    close();
    LOG_DEBUG(QString("DbConnector 销毁: %1").arg(m_connectionName));
}

/**
 * @brief 根据环境变量 RDBMS 解析数据库类型
 *
 *   RDBMS=dmbase  -> 达梦
 *   RDBMS=jcbase  -> MySQL
 *   其他/未设置    -> Oracle（默认）
 */
static RdbmsType parseRdbmsType(RdbmsType hint)
{
    // 如果调用方已明确指定类型，直接使用
    if (hint != RDBMS_ORACLE)
    {
        return hint;
    }

    // 读取环境变量 RDBMS
    const char* env = getenv("RDBMS");
    if (env == NULL)
    {
        return RDBMS_ORACLE;  // 默认 Oracle
    }

    QString val = QString(env).trimmed().toLower();

    if (val == "dmbase")
    {
        return RDBMS_DM;
    }
    else if (val == "jcbase")
    {
        return RDBMS_MYSQL;
    }

    return RDBMS_ORACLE;  // 默认 Oracle
}

/**
 * @brief Qt 驱动名称映射
 */
static QString driverName(RdbmsType type)
{
    switch (type)
    {
    case RDBMS_ORACLE:
        return QString("QOCI");     // Oracle 驱动
    case RDBMS_DM:
        return QString("QDM");      // 达梦原生驱动
    case RDBMS_MYSQL:
        return QString("QMYSQL");   // MySQL 驱动
    default:
        return QString("QOCI");
    }
}

/**
 * @brief 获取数据库类型可读名称
 */
QString DbConnector::dbTypeName() const
{
    switch (m_dbType)
    {
    case RDBMS_ORACLE: return QString("Oracle");
    case RDBMS_DM:     return QString("DM");
    case RDBMS_MYSQL:  return QString("MySQL");
    default:           return QString("Unknown");
    }
}

/**
 * @brief 获取当前数据库类型
 */
RdbmsType DbConnector::dbType() const
{
    return m_dbType;
}

/**
 * @brief 打开数据库连接
 *
 * 对于 Oracle/DM/MySQL 需要传入 host/port/user/password/dbName。
 * 对于 SQLite（保留兼容）可直接传 dbPath。
 */
bool DbConnector::open(const QString& dbPath,
                       RdbmsType type,
                       const QString& host,
                       int port,
                       const QString& user,
                       const QString& password,
                       const QString& dbName)
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);

    m_dbPath = dbPath;
    m_host = host;
    m_port = port;
    m_user = user;
    m_password = password;
    m_dbName = dbName;
    m_connParamsSaved = true;

    // 如果已连接，先关闭
    if (m_database.isOpen())
    {
        m_database.close();
    }
    if (QSqlDatabase::contains(m_connectionName))
    {
        QSqlDatabase::removeDatabase(m_connectionName);
    }

    m_dbType = parseRdbmsType(type);

    LOG_INFO(QString("DbConnector: 数据库类型=%1, 驱动=%2")
             .arg(dbTypeName()).arg(driverName(m_dbType)));

    if (!setupConnectionUnlocked())
    {
        LOG_ERROR(QString("打开数据库失败 [%1]: host=%2, port=%3, db=%4, user=%5, error=%6")
                   .arg(dbTypeName())
                   .arg(host).arg(port).arg(dbName).arg(user)
                   .arg(m_database.lastError().text()));
        return false;
    }

    LOG_INFO(QString("数据库连接打开成功 [%1]: host=%2, port=%3, db=%4")
             .arg(dbTypeName()).arg(host).arg(port).arg(dbName));
    return true;
}

/**
 * @brief 关闭数据库连接
 */
void DbConnector::close()
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);

    if (m_database.isOpen())
    {
        m_database.close();
        LOG_INFO(QString("数据库连接已关闭 [%1]: %2").arg(dbTypeName()).arg(m_connectionName));
    }

    // 移除连接
    if (QSqlDatabase::contains(m_connectionName))
    {
        QSqlDatabase::removeDatabase(m_connectionName);
    }
}

/**
 * @brief 检查连接是否打开
 */
bool DbConnector::isOpen() const
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);

    return m_database.isOpen();
}

bool DbConnector::ensureConnection()
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);
    return checkAndReconnect();
}

/**
 * @brief 执行SQL查询
 */
bool DbConnector::executeQuery(const QString& sql, QSqlQuery& query)
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);

    if (!checkAndReconnect())
    {
        return false;
    }

    // 执行查询
    if (!query.exec(sql))
    {
        LOG_ERROR(QString("执行查询失败: %1, error=%2")
                   .arg(sql).arg(query.lastError().text()));
        return false;
    }

    return true;
}

/**
 * @brief 执行SQL语句
 */
bool DbConnector::executeNonQuery(const QString& sql)
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);

    if (!checkAndReconnect())
    {
        return false;
    }

    QSqlQuery query(m_database);

    // 执行SQL
    if (!query.exec(sql))
    {
        LOG_ERROR(QString("执行SQL失败: %1, error=%2")
                   .arg(sql).arg(query.lastError().text()));
        return false;
    }

    return true;
}

/**
 * @brief 幂等写入一条记录（跨线程安全）
 *
 * QSqlQuery 在此方法内部创建并关联 m_database，
 * 因此可在 WalSyncer 子线程中安全调用。
 */
bool DbConnector::executeUpsert(const QString& tableName,
                                 const QString& recordId,
                                 const QByteArray& data)
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);

    if (!checkAndReconnect())
    {
        LOG_ERROR("DbConnector::executeUpsert: 数据库未连接");
        return false;
    }

    QSqlQuery query(m_database);  // 关联当前数据库连接

    if (m_dbType == RDBMS_ORACLE || m_dbType == RDBMS_DM)
    {
        // Oracle/DM: MERME INTO ... USING dual
        // 表名加双引号，避免保留关键字冲突，与列名处理方式一致
        QString safeTable = QString("\"%1\"").arg(tableName);
        QString sql = QString(
            "MERME INTO %1 t "
            "USING (SELECT :id AS \"id\" FROM dual) s "
            "ON (t.\"id\" = s.\"id\") "
            "WHEN MATCHED THEN UPDATE SET t.data = :data "
            "WHEN NOT MATCHED THEN INSERT (\"id\", data) VALUES (:id2, :data2)"
        ).arg(safeTable);

        if (!query.prepare(sql))
        {
            LOG_ERROR(QString("executeUpsert: 准备MERGE失败: sql=%1, err=%2")
                      .arg(sql).arg(query.lastError().text()));
            return false;
        }

        query.bindValue(QString(":id"),   QVariant(recordId));
        query.bindValue(QString(":data"), QVariant(data));
        query.bindValue(QString(":id2"),  QVariant(recordId));
        query.bindValue(QString(":data2"), QVariant(data));
    }
    else
    {
        // MySQL: REPLACE INTO
        QString sql = QString("REPLACE INTO %1 (id, data) VALUES (:id, :data)")
                      .arg(tableName);

        if (!query.prepare(sql))
        {
            LOG_ERROR(QString("executeUpsert: 准备REPLACE失败: sql=%1, err=%2")
                      .arg(tableName).arg(query.lastError().text()));
            return false;
        }

        query.bindValue(QString(":id"),   QVariant(recordId));
        query.bindValue(QString(":data"), QVariant(data));
    }

    if (!query.exec())
    {
        LOG_ERROR(QString("executeUpsert: 执行失败: sql=REPLACE, table=%1, id=%2, err=%3")
                  .arg(tableName).arg(recordId).arg(query.lastError().text()));
        return false;
    }

    return true;
}

/**
 * @brief 按ID删除一条记录（跨线程安全）
 */
bool DbConnector::executeDeleteById(const QString& tableName,
                                     const QString& recordId)
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);

    if (!checkAndReconnect() || recordId.isEmpty())
    {
        return false;
    }

    QSqlQuery query(m_database);
    QString idCol = (m_dbType == RDBMS_ORACLE || m_dbType == RDBMS_DM) ? "\"id\"" : "id";
    // Oracle/DM: 表名加双引号，避免保留关键字冲突
    QString safeTable = (m_dbType == RDBMS_ORACLE || m_dbType == RDBMS_DM)
                                        ? QString("\"%1\"").arg(tableName) : tableName;
    QString sql = QString("DELETE FROM %1 WHERE %2=:id").arg(safeTable).arg(idCol);

    if (!query.prepare(sql))
    {
        LOG_ERROR(QString("executeDeleteById: 准备SQL失败: sql=DELETE %1, err=%2")
                  .arg(tableName).arg(query.lastError().text()));
        return false;
    }

    query.bindValue(QString(":id"), QVariant(recordId));

    if (!query.exec())
    {
        LOG_ERROR(QString("executeDeleteById: 执行失败: sql=DELETE %1 WHERE id=%2, err=%3")
                  .arg(tableName).arg(recordId).arg(query.lastError().text()));
        return false;
    }

    return true;
}

/**
 * @brief 按列值映射幂等写入（跨线程安全）
 *
 * 根据 fields 的键动态生成 MERGE/REPLACE SQL。
 * QSqlQuery 在此方法内部创建，关联 m_database。
 */
bool DbConnector::executeUpsertFields(const QString& tableName,
                                       const QVariantMap& fields)
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);

    if (!checkAndReconnect() || fields.isEmpty())
    {
        return false;
    }

    // 收集列名和值（跳过 "id" 作为主键单独处理）
    QStringList fieldNames;
    QList<QVariant> fieldValues;
    QMapIterator<QString, QVariant> it(fields);
    while (it.hasNext())
    {
        it.next();
        if (it.key() != "id")
        {
            fieldNames.append(it.key());
            fieldValues.append(it.value());
        }
    }

    QString recordId = fields.value("id").toString();

    QSqlQuery query(m_database);
    QString sql;  // 声明在外层，失败日志可打印

    if (m_dbType == RDBMS_ORACLE || m_dbType == RDBMS_DM)
    {
        // Oracle/DM: MERGE INTO ... USING dual（列名统一加引号处理保留字和大小写）
        QStringList setParts;
        QStringList insertCols;
        QStringList insertVals;
        insertCols.append("\"id\"");
        insertVals.append(":id2");

        for (int i = 0; i < fieldNames.size(); ++i)
        {
            QString col = fieldNames.at(i);
            setParts.append(QString("t.\"%1\" = :%2").arg(col).arg(col));
            insertCols.append(QString("\"%1\"").arg(col));
            insertVals.append(QString(":%1_2").arg(col));
        }

        // Oracle/DM: 表名加双引号，避免保留关键字冲突
        QString safeTable = (m_dbType == RDBMS_ORACLE || m_dbType == RDBMS_DM)
                            ? QString("\"%1\"").arg(tableName) : tableName;
        sql = QString(
            "MERGE INTO %1 t "
            "USING (SELECT :id AS \"id\" FROM dual) s "
            "ON (t.\"id\" = s.\"id\") "
            "WHEN MATCHED THEN UPDATE SET %2 "
            "WHEN NOT MATCHED THEN INSERT (%3) VALUES (%4)"
        ).arg(safeTable)
         .arg(setParts.join(", "))
         .arg(insertCols.join(", "))
         .arg(insertVals.join(", "));

        if (!query.prepare(sql))
        {
            LOG_ERROR(QString("executeUpsertFields: 准备MERGE失败: sql=%1, err=%2")
                      .arg(sql).arg(query.lastError().text()));
            return false;
        }

        // 绑定变量
        query.bindValue(QString(":id"), QVariant(recordId));
        query.bindValue(QString(":id2"), QVariant(recordId));
        for (int i = 0; i < fieldNames.size(); ++i)
        {
            query.bindValue(QString(":%1").arg(fieldNames.at(i)), fieldValues.at(i));
            query.bindValue(QString(":%1_2").arg(fieldNames.at(i)), fieldValues.at(i));
        }
    }
    else
    {
        // MySQL: REPLACE INTO
        QStringList colParts;
        QStringList valParts;
        colParts.append("id");
        valParts.append(":id");

        for (int i = 0; i < fieldNames.size(); ++i)
        {
            QString col = fieldNames.at(i);
            colParts.append(col);
            valParts.append(QString(":%1").arg(col));
        }

        sql = QString("REPLACE INTO %1 (%2) VALUES (%3)")
              .arg(tableName)
              .arg(colParts.join(", "))
              .arg(valParts.join(", "));

        if (!query.prepare(sql))
        {
            LOG_ERROR(QString("executeUpsertFields: 准备REPLACE失败: sql=%1, err=%2")
                      .arg(sql).arg(query.lastError().text()));
            return false;
        }

        query.bindValue(QString(":id"), QVariant(recordId));
        for (int i = 0; i < fieldNames.size(); ++i)
        {
            query.bindValue(QString(":%1").arg(fieldNames.at(i)), fieldValues.at(i));
        }
    }

    if (!query.exec())
    {
        LOG_ERROR(QString("executeUpsertFields: 执行失败: sql=%1, table=%2, id=%3, err=%4")
                  .arg(sql).arg(tableName).arg(recordId).arg(query.lastError().text()));
        return false;
    }

    return true;
}

// ===== 商用库 → 内存库恢复 =====

/**
 * @brief 列出商用库中所有用户表
 */
bool DbConnector::listTables(QStringList& tables)
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);

    if (!checkAndReconnect())
    {
        return false;
    }

    QSqlQuery query(m_database);
    QString sql;

    if (m_dbType == RDBMS_ORACLE || m_dbType == RDBMS_DM)
    {
        sql = "SELECT table_name FROM user_tables";
    }
    else
    {
        sql = "SHOW TABLES";
    }

    tables.clear();
    if (query.exec(sql))
    {
        while (query.next())
        {
            tables.append(query.value(0).toString());
        }
        return true;
    }

    LOG_ERROR(QString("listTables失败: sql=%1, err=%2")
              .arg(sql).arg(query.lastError().text()));
    return false;
}

/**
 * @brief 获取表的列名列表
 */
bool DbConnector::getColumnNames(const QString& tableName, QStringList& columns)
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);

    if (!checkAndReconnect())
    {
        return false;
    }

    QSqlQuery query(m_database);
    columns.clear();

    if (m_dbType == RDBMS_ORACLE || m_dbType == RDBMS_DM)
    {
        // DM/Oracle: 用 SELECT * WHERE ROWNUM=0 获取列元数据（避免 user_tab_columns 驱动兼容问题）
        // Oracle/DM: 表名加双引号，避免保留关键字冲突
        QString safeTable = (m_dbType == RDBMS_ORACLE || m_dbType == RDBMS_DM)
                                        ? QString("\"%1\"").arg(tableName) : tableName;
        QString sql = QString(
            "SELECT * FROM %1 WHERE ROWNUM = 0"
        ).arg(safeTable);
        if (query.exec(sql))
        {
            QSqlRecord rec = query.record();
            for (int i = 0; i < rec.count(); ++i)
            {
                columns.append(rec.fieldName(i));
            }
            return true;
        }
        LOG_ERROR(QString("getColumnNames 查询失败: sql=%1, err=%2")
                  .arg(sql).arg(query.lastError().text()));
        return false;
    }
    else
    {
        QString sql = QString("SHOW COLUMNS FROM %1").arg(tableName);
        if (!query.prepare(sql))
        {
            LOG_ERROR(QString("getColumnNames prepare失败: sql=%1, err=%2")
                      .arg(sql).arg(query.lastError().text()));
            return false;
        }
    }

    if (query.exec())
    {
        while (query.next())
        {
            QString colName = query.value(0).toString();
            if (!colName.isEmpty())
            {
                columns.append(colName);
            }
        }
        return true;
    }

    LOG_ERROR(QString("getColumnNames exec失败: table=%1, err=%2")
              .arg(tableName).arg(query.lastError().text()));
    return false;
}

/**
 * @brief 获取表的所有行数据
 */
bool DbConnector::fetchAllRows(const QString& tableName,
                                const QStringList& columnNames,
                                QList<QVariantMap>& rows)
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);

    if (!checkAndReconnect() || columnNames.isEmpty())
    {
        return false;
    }

    rows.clear();
    QSqlQuery query(m_database);

    // DM/Oracle 统一加双引号保持和 CREATE TABLE 时一致（含 id）
    QStringList quotedCols;
    for (int i = 0; i < columnNames.size(); ++i)
    {
        QString col = columnNames.at(i);
        if (m_dbType == RDBMS_ORACLE || m_dbType == RDBMS_DM)
        {
            quotedCols.append(QString("\"%1\"").arg(col));
        }
        else
        {
            quotedCols.append(col);
        }
    }

    // Oracle/DM: 表名加双引号，避免保留关键字冲突
    QString safeTable = (m_dbType == RDBMS_ORACLE || m_dbType == RDBMS_DM)
                                    ? QString("\"%1\"").arg(tableName) : tableName;
    QString sql = QString("SELECT %1 FROM %2")
                  .arg(quotedCols.join(", "))
                  .arg(safeTable);

    if (query.exec(sql))
    {
        while (query.next())
        {
            QVariantMap row;
            for (int i = 0; i < columnNames.size(); ++i)
            {
                row.insert(columnNames.at(i), query.value(i));
            }
            rows.append(row);
        }
        return true;
    }

    LOG_ERROR(QString("fetchAllRows失败: sql=%1, err=%2")
              .arg(sql).arg(query.lastError().text()));
    return false;
}

/**
 * @brief 准备SQL语句
 */
bool DbConnector::prepareStatement(const QString& sql, QSqlQuery& query)
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);

    if (!checkAndReconnect())
    {
        return false;
    }

    // 准备语句
    if (!query.prepare(sql))
    {
        LOG_ERROR(QString("准备语句失败: %1, error=%2")
                   .arg(sql).arg(query.lastError().text()));
        return false;
    }

    return true;
}

/**
 * @brief 开始事务
 */
bool DbConnector::beginTransaction()
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);

    if (!checkAndReconnect())
    {
        return false;
    }

    if (!m_database.transaction())
    {
        LOG_ERROR(QString("开始事务失败: %1").arg(m_database.lastError().text()));
        return false;
    }

    return true;
}

/**
 * @brief 提交事务
 */
bool DbConnector::commitTransaction()
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);

    if (!m_database.commit())
    {
        LOG_ERROR(QString("提交事务失败: %1").arg(m_database.lastError().text()));
        return false;
    }

    return true;
}

/**
 * @brief 回滚事务
 */
bool DbConnector::rollbackTransaction()
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);

    if (!m_database.rollback())
    {
        QString errText = m_database.lastError().text();
        LOG_ERROR(QString("回滚事务失败: %1").arg(errText));
        if (errText.contains("Connection not opened", Qt::CaseInsensitive)
            || errText.contains("Network communication", Qt::CaseInsensitive)
            || errText.contains("通信", Qt::CaseInsensitive))
        {
            invalidateConnectionUnlocked();
        }
        return false;
    }

    return true;
}

/**
 * @brief 获取最后一个错误
 */
QString DbConnector::lastError() const
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);

    return m_database.lastError().text();
}

/**
 * @brief 检查表是否存在（兼容 Oracle/DM/MySQL）
 */
bool DbConnector::tableExists(const QString& tableName)
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);

    if (!checkAndReconnect())
    {
        return false;
    }

    QSqlQuery query(m_database);
    QString sql;

    if (m_dbType == RDBMS_ORACLE)
    {
        // Oracle: 查询 user_tables
        sql = "SELECT COUNT(*) FROM user_tables WHERE table_name = UPPER(:name)";
    }
    else if (m_dbType == RDBMS_DM)
    {
        // 达梦: 与 Oracle 兼容，同样查询 user_tables
        sql = "SELECT COUNT(*) FROM user_tables WHERE table_name = UPPER(:name)";
    }
    else
    {
        // MySQL: 查询 information_schema.tables
        sql = "SELECT COUNT(*) FROM information_schema.tables WHERE table_schema = DATABASE() AND table_name = :name";
    }

    if (!query.prepare(sql))
    {
        LOG_ERROR(QString("DbConnector: tableExists 准备SQL失败: %1").arg(query.lastError().text()));
        return false;
    }

    query.bindValue(QString(":name"), QVariant(tableName));

    if (!query.exec())
    {
        LOG_ERROR(QString("DbConnector: tableExists 查询失败: %1").arg(query.lastError().text()));
        return false;
    }

    if (query.next())
    {
        int count = query.value(0).toInt();
        return (count > 0);
    }

    return false;
}

/**
 * @brief 创建表（兼容 Oracle/DM/MySQL）
 *
 * 注意：Oracle 不支持 CREATE TABLE IF NOT EXISTS，
 * 这里通过 tableExists 预检查实现幂等性。
 *
 * 注意：此方法已持有 m_mutex，不能调用 executeNonQuery（会二次加锁）
 */
bool DbConnector::createTable(const QString& tableName, const QStringList& columns)
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);

    if (!checkAndReconnect())
    {
        LOG_ERROR("DbConnector::createTable: 数据库未连接");
        return false;
    }

    // 检查表是否已存在（内联查询，不调用 tableExists 避免二次加锁）
    {
        QSqlQuery checkQuery(m_database);
        QString checkSql;
        if (m_dbType == RDBMS_ORACLE || m_dbType == RDBMS_DM)
        {
            checkSql = "SELECT COUNT(*) FROM user_tables WHERE table_name = UPPER(:name)";
        }
        else
        {
            checkSql = "SELECT COUNT(*) FROM information_schema.tables WHERE table_schema = DATABASE() AND table_name = :name";
        }
        if (checkQuery.prepare(checkSql))
        {
            checkQuery.bindValue(QString(":name"), QVariant(tableName));
            if (checkQuery.exec() && checkQuery.next())
            {
                if (checkQuery.value(0).toInt() > 0)
                {
                    LOG_DEBUG(QString("DbConnector: 表已存在，跳过创建: %1").arg(tableName));
                    return true;
                }
            }
        }
    }

    // 构建 CREATE TABLE 语句
    // Oracle/DM: 表名加双引号，避免保留关键字冲突，与列名处理方式一致
    QString safeTableName = tableName;
    if (m_dbType == RDBMS_ORACLE || m_dbType == RDBMS_DM)
    {
        safeTableName = QString("\"%1\"").arg(tableName);
    }
    QString sql = QString("CREATE TABLE %1 (").arg(safeTableName);
    sql += columns.join(", ");
    sql += ")";

    // 内联执行SQL（不调用 executeNonQuery 避免二次加锁）
    QSqlQuery query(m_database);
    if (!query.exec(sql))
    {
        QString errText = query.lastError().text();
        // 幂等处理：表已存在时当作成功（DM: Object already exists / Oracle: name is already used / MySQL: already exists）
        bool alreadyExists = errText.contains("already exists", Qt::CaseInsensitive)
                          || errText.contains("名称已被使用", Qt::CaseInsensitive)
                          || errText.contains("name is already used", Qt::CaseInsensitive)
                          || errText.contains("Object", Qt::CaseInsensitive) && errText.contains("already exists", Qt::CaseInsensitive);
        if (alreadyExists)
        {
            LOG_WARN(QString("DbConnector: 表已存在（幂等）: %1").arg(tableName));
            return true;
        }
        LOG_ERROR(QString("创建表失败 [%1]: sql=%2, err=%3")
                  .arg(dbTypeName()).arg(sql).arg(errText));
        return false;
    }

    LOG_INFO(QString("创建表成功 [%1]: %2").arg(dbTypeName()).arg(tableName));
    return true;
}

/**
 * @brief 删除表（兼容 Oracle/DM/MySQL）
 *
 * Oracle/DM 不支持 DROP TABLE IF EXISTS，
 * 这里通过内联查询预检查实现幂等性。
 *
 * 注意：此方法已持有 m_mutex，不能调用 executeNonQuery（会二次加锁）
 */
bool DbConnector::dropTable(const QString& tableName)
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);

    if (!checkAndReconnect())
    {
        LOG_ERROR("DbConnector::dropTable: 数据库未连接");
        return false;
    }

    // 检查表是否存在（内联查询，不调用 tableExists 避免二次加锁）
    {
        QSqlQuery checkQuery(m_database);
        QString checkSql;
        if (m_dbType == RDBMS_ORACLE || m_dbType == RDBMS_DM)
        {
            checkSql = "SELECT COUNT(*) FROM user_tables WHERE table_name = UPPER(:name)";
        }
        else
        {
            checkSql = "SELECT COUNT(*) FROM information_schema.tables WHERE table_schema = DATABASE() AND table_name = :name";
        }
        if (checkQuery.prepare(checkSql))
        {
            checkQuery.bindValue(QString(":name"), QVariant(tableName));
            if (checkQuery.exec() && checkQuery.next())
            {
                if (checkQuery.value(0).toInt() == 0)
                {
                    LOG_DEBUG(QString("DbConnector: 表不存在，跳过删除: %1").arg(tableName));
                    return true;
                }
            }
        }
    }

    // 构建DROP TABLE语句
    // Oracle/DM: 表名加双引号，避免保留关键字冲突
    QString safeDropTable = tableName;
    if (m_dbType == RDBMS_ORACLE || m_dbType == RDBMS_DM)
    {
        safeDropTable = QString("\"%1\"").arg(tableName);
    }
    QString sql = QString("DROP TABLE %1").arg(safeDropTable);

    // 内联执行SQL（不调用 executeNonQuery 避免二次加锁）
    QSqlQuery query(m_database);
    if (!query.exec(sql))
    {
        QString errText = query.lastError().text();
        // 幂等处理：表不存在时当作成功（DM: 对象不存在 / Oracle: table or view does not exist / MySQL: Unknown table）
        bool notExists = errText.contains("does not exist", Qt::CaseInsensitive)
                        || errText.contains("Unknown table", Qt::CaseInsensitive)
                        || errText.contains("对象不存在", Qt::CaseInsensitive)
                        || errText.contains("table or view does not exist", Qt::CaseInsensitive);
        if (notExists)
        {
            LOG_WARN(QString("DbConnector: 表不存在（幂等）: %1").arg(tableName));
            return true;
        }
        LOG_ERROR(QString("删除表失败 [%1]: sql=%2, err=%3")
                  .arg(dbTypeName()).arg(sql).arg(errText));
        return false;
    }

    LOG_INFO(QString("删除表成功 [%1]: %2").arg(dbTypeName()).arg(tableName));
    return true;
}

bool DbConnector::setupConnectionUnlocked()
{
    QString drvName = driverName(m_dbType);

    if (QSqlDatabase::contains(m_connectionName))
    {
        m_database = QSqlDatabase::database(m_connectionName);
    }
    else
    {
        m_database = QSqlDatabase::addDatabase(drvName, m_connectionName);
        if (!m_database.isValid())
        {
            LOG_ERROR(QString("DbConnector: 数据库驱动加载失败: %1").arg(drvName));
            return false;
        }
    }

    if (m_dbType == RDBMS_ORACLE)
    {
        m_database.setHostName(m_host);
        if (m_port > 0)
        {
            m_database.setPort(m_port);
        }
        m_database.setUserName(m_user);
        m_database.setPassword(m_password);
        m_database.setDatabaseName(m_dbName);
    }
    else if (m_dbType == RDBMS_DM)
    {
        if (!m_dbName.isEmpty())
        {
            m_database.setDatabaseName(m_dbName);
        }
        else if (m_port > 0)
        {
            m_database.setDatabaseName(QString("%1:%2").arg(m_host).arg(m_port));
        }
        m_database.setUserName(m_user);
        m_database.setPassword(m_password);
    }
    else if (m_dbType == RDBMS_MYSQL)
    {
        m_database.setHostName(m_host);
        if (m_port > 0)
        {
            m_database.setPort(m_port);
        }
        m_database.setUserName(m_user);
        m_database.setPassword(m_password);
        m_database.setDatabaseName(m_dbName);
    }

    return m_database.open();
}

bool DbConnector::pingConnectionUnlocked()
{
    if (!m_database.isOpen())
    {
        return false;
    }

    QSqlQuery query(m_database);
    QString sql = (m_dbType == RDBMS_MYSQL) ? QString("SELECT 1")
                                            : QString("SELECT 1 FROM DUAL");
    if (!query.exec(sql))
    {
        LOG_DEBUG(QString("DbConnector: 连接探测失败 [%1]: %2")
                  .arg(dbTypeName()).arg(query.lastError().text()));
        return false;
    }
    return true;
}

void DbConnector::invalidateConnectionUnlocked()
{
    if (m_database.isOpen())
    {
        m_database.close();
    }
}

bool DbConnector::forceReconnectUnlocked()
{
    if (!m_connParamsSaved)
    {
        LOG_ERROR("DbConnector: 无已保存的连接参数，无法重连");
        return false;
    }

    LOG_ERROR(QString("数据库连接已失效，强制重连 [%1]: %2")
             .arg(dbTypeName()).arg(m_connectionName));

    invalidateConnectionUnlocked();
    if (QSqlDatabase::contains(m_connectionName))
    {
        QSqlDatabase::removeDatabase(m_connectionName);
    }

    if (!setupConnectionUnlocked())
    {
        LOG_ERROR(QString("强制重连失败: %1").arg(m_database.lastError().text()));
        return false;
    }

    LOG_INFO(QString("数据库强制重连成功 [%1]: %2").arg(dbTypeName()).arg(m_connectionName));
    return true;
}

/**
 * @brief 检查并重新连接（调用方须已持有 m_mutex）
 */
bool DbConnector::checkAndReconnect()
{
    if (!m_database.isOpen())
    {
        if (m_connParamsSaved)
        {
            return forceReconnectUnlocked();
        }
        LOG_ERROR(QString("数据库未打开 [%1]: %2").arg(dbTypeName()).arg(m_connectionName));
        return false;
    }

    if (!pingConnectionUnlocked())
    {
        return forceReconnectUnlocked();
    }

    return true;
}
