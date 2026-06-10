/**
 * @file walsyncer.cpp
 * @brief WAL同步器实现 - 从WAL文件同步数据到商用库
 * @author SimpleIMDB Team
 * @date 2024
 */

#include "walsyncer.h"
#include "wal/walmanager.h"
#include "wal/walreader.h"
#include "wal/walentry.h"
#include "persistence/dbconnector.h"
#include "storage/record.h"
#include "common/logger.h"
#include <QFile>
#include <QTextStream>

/**
 * @brief 构造函数
 */
WalSyncer::WalSyncer(QObject* parent)
    : QThread(parent)
    , m_walManager(NULL)
    , m_connector(NULL)
    , m_reader(NULL)
    , m_checkpointFile("wal/.checkpoint")
    , m_syncedCount(0)
    , m_checkIntervalMs(1000)  // 默认1秒
    , m_stopped(false)
{
    LOG_DEBUG("WalSyncer 创建");
}

/**
 * @brief 析构函数
 */
WalSyncer::~WalSyncer()
{
    stop();
    wait();

    if (m_reader != NULL)
    {
        delete m_reader;
        m_reader = NULL;
    }

    LOG_DEBUG("WalSyncer 销毁");
}

/**
 * @brief 设置WAL管理器
 */
void WalSyncer::setWalManager(WalManager* manager)
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);

    m_walManager = manager;

    // 创建/重建WAL读取器
    if (m_reader != NULL)
    {
        delete m_reader;
    }
    m_reader = new WalReader(this);
    m_reader->setWalManager(manager);
}

/**
 * @brief 设置数据库连接器
 */
void WalSyncer::setDbConnector(DbConnector* connector)
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);

    m_connector = connector;
}

/**
 * @brief 设置检查间隔
 */
void WalSyncer::setCheckInterval(int intervalMs)
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);

    m_checkIntervalMs = intervalMs;
}

/**
 * @brief 获取检查间隔
 */
int WalSyncer::getCheckInterval() const
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);

    return m_checkIntervalMs;
}

/**
 * @brief 设置checkpoint文件路径
 */
void WalSyncer::setCheckpointFile(const QString& path)
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);

    m_checkpointFile = path;
}

/**
 * @brief 获取已同步条目数
 */
int WalSyncer::getSyncedCount() const
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);

    return m_syncedCount;
}

/**
 * @brief 获取待同步条目数
 */
int WalSyncer::getPendingCount() const
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);

    if (m_reader == NULL)
    {
        return 0;
    }

    int total = m_reader->readAll().size();
    return (total > m_syncedCount) ? (total - m_syncedCount) : 0;
}

bool WalSyncer::isFullySynced() const
{
    return getPendingCount() == 0;
}

/**
 * @brief 停止同步线程
 */
void WalSyncer::stop()
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);

    m_stopped = true;
}

/**
 * @brief 线程运行函数
 *
 * 主循环逻辑：
 * 1. 等待 m_checkIntervalMs
 * 2. 读取WAL文件所有条目
 * 3. 跳过已同步的条目（m_syncedCount）
 * 4. 逐条同步新条目到商用库
 * 5. 成功后更新 m_syncedCount 并保存checkpoint
 */
void WalSyncer::run()
{
    LOG_INFO("WalSyncer 线程启动");

    if (m_walManager == NULL || m_reader == NULL)
    {
        LOG_ERROR("WalSyncer: WalManager或WalReader未设置");
        return;
    }

    if (m_connector == NULL)
    {
        LOG_ERROR("WalSyncer: DbConnector未设置");
        return;
    }

    // 加载checkpoint
    loadCheckpoint();
    LOG_INFO(QString("WalSyncer: checkpoint = %1 条").arg(m_syncedCount));

    while (!m_stopped)
    {
        // 休眠等待（QThread::msleep 是 protected 方法，子类可直接调用）
        msleep(m_checkIntervalMs);

        // 检查停止标志
        {
            QMutexLocker locker(&m_mutex);
            Q_UNUSED(locker);
            if (m_stopped)
            {
                break;
            }
        }

        // 读取WAL所有条目
        QList<WalEntry> allEntries = m_reader->readAll();
        int totalEntries = allEntries.size();

        if (totalEntries <= m_syncedCount)
        {
            continue;  // 没有新条目
        }

        // 有新条目需要同步
        int newCount = totalEntries - m_syncedCount;
        LOG_INFO(QString("WalSyncer: 发现 %1 条新WAL条目待同步").arg(newCount));

        // 检查商用库连接（含断线探测与重连）
        if (!m_connector->ensureConnection())
        {
            LOG_ERROR("WalSyncer: 商用库未连接或重连失败，跳过本次同步（条目不丢失）");
            emit syncError(QString("商用库未连接, %1 条待同步").arg(newCount));
            continue;
        }

        // 开始事务
        if (!m_connector->beginTransaction())
        {
            LOG_ERROR("WalSyncer: 开始事务失败，跳过本次同步");
            continue;
        }

        bool batchOk = true;
        int synced = 0;

        for (int i = m_syncedCount; i < totalEntries && !m_stopped; ++i)
        {
            const WalEntry& entry = allEntries.at(i);

            // 验证校验和
            if (!entry.validateChecksum())
            {
                LOG_ERROR(QString("WalSyncer: WAL条目校验和错误，跳过: idx=%1").arg(i));
                ++synced;  // 跳过但计入已处理
                continue;
            }

            bool ok = false;

            switch (entry.operation)
            {
            case WAL_CREATE:
                ok = createTableInDb(entry.tableName, entry.data);
                break;

            case WAL_DROP:
                ok = dropTableInDb(entry.tableName);
                break;

            case WAL_INSERT:
                {
                    // 从WAL数据反序列化Record获取ID
                    Record record;
                    if (record.fromByteArray(entry.data))
                    {
                        ok = syncRecord(entry.tableName, record.getId(), entry.data);
                    }
                    else
                    {
                        LOG_ERROR(QString("WalSyncer: 反序列化INSERT记录失败: idx=%1, table=%2")
                                  .arg(i).arg(entry.tableName));
                        ok = false;
                    }
                }
                break;

            case WAL_UPDATE:
                {
                    Record record;
                    if (record.fromByteArray(entry.data))
                    {
                        ok = syncRecord(entry.tableName, record.getId(), entry.data);
                    }
                    else
                    {
                        LOG_ERROR(QString("WalSyncer: 反序列化UPDATE记录失败: idx=%1, table=%2")
                                  .arg(i).arg(entry.tableName));
                        ok = false;
                    }
                }
                break;

            case WAL_DELETE:
                {
                    Record record;
                    if (record.fromByteArray(entry.data))
                    {
                        ok = m_connector->executeDeleteById(entry.tableName, record.getId());
                        if (!ok)
                        {
                            LOG_ERROR(QString("WalSyncer: DELETE失败: table=%1, id=%2")
                                      .arg(entry.tableName).arg(record.getId()));
                        }
                    }
                    else
                    {
                        LOG_ERROR(QString("WalSyncer: 反序列化DELETE记录失败: idx=%1").arg(i));
                        ok = false;
                    }
                }
                break;

            case WAL_SET_PK:
                // 先删旧主键，再加新主键（实现主键切换）
                {
                    QString newPk = QString::fromUtf8(entry.data.constData(), entry.data.size());
                    if (newPk.isEmpty()) { ok = true; break; }

                    // 1. 删除现有主键（忽略不存在的错误）
                    QString dropSql = QString("ALTER TABLE %1 DROP PRIMARY KEY")
                                      .arg(entry.tableName);
                    m_connector->executeNonQuery(dropSql);
                    // DROP PRIMARY KEY 失败不阻断（可能并无主键）

                    // 2. 添加新主键
                    QString addSql = QString("ALTER TABLE %1 ADD PRIMARY KEY (\"%2\")")
                                     .arg(entry.tableName).arg(newPk);
                    ok = m_connector->executeNonQuery(addSql);
                    if (ok)
                    {
                        LOG_INFO(QString("WalSyncer: 商用库设置主键: %1.\"%2\"")
                                  .arg(entry.tableName).arg(newPk));
                    }
                    else
                    {
                        LOG_ERROR(QString("WalSyncer: 商用库设置主键失败: %1.%2")
                                  .arg(entry.tableName).arg(newPk));
                        ok = true;  // 幂等，不阻断
                    }
                }
                break;

            case WAL_CREATE_INDEX:
                // CREATE_INDEX: 在商用库中创建索引
                {
                    QString idxCol = QString::fromUtf8(entry.data.constData(), entry.data.size());
                    QString idxName = QString("idx_%1_%2").arg(entry.tableName).arg(idxCol);
                    QString sql = QString("CREATE INDEX %1 ON %2 (%3)")
                                  .arg(idxName).arg(entry.tableName).arg(idxCol);
                    ok = m_connector->executeNonQuery(sql);
                    if (ok)
                    {
                        LOG_INFO(QString("WalSyncer: 商用库创建索引: %1").arg(idxName));
                    }
                }
                break;

            default:
                // WAL_UNKNOWN 等跳过
                ++synced;
                continue;
            }

            if (ok)
            {
                ++synced;
            }
            else
            {
                LOG_ERROR(QString("WalSyncer: 同步失败: idx=%1, table=%2, op=%3")
                          .arg(i).arg(entry.tableName).arg(entry.operation));
                batchOk = false;
                break;  // 遇到错误立即中断本批次
            }
        }

        if (batchOk && synced > 0)
        {
            // 提交事务
            if (m_connector->commitTransaction())
            {
                m_syncedCount += synced;
                saveCheckpoint();
                LOG_INFO(QString("WalSyncer: 成功同步 %1 条，总计 %2 条")
                          .arg(synced).arg(m_syncedCount));
                emit syncCompleted(synced);
            }
            else
            {
                m_connector->rollbackTransaction();
                LOG_ERROR("WalSyncer: 提交事务失败，下次重试");
                emit syncError("提交事务失败");
            }
        }
        else if (!batchOk)
        {
            // 回滚事务
            m_connector->rollbackTransaction();
            LOG_ERROR("WalSyncer: 本批次存在错误，已回滚，下次重试");
        }
        else
        {
            // synced == 0 且 batchOk，直接提交空事务
            m_connector->commitTransaction();
        }
    }

    LOG_INFO("WalSyncer 线程停止");
}

bool WalSyncer::readCheckpointFile(const QString& path, int& outCount)
{
    outCount = 0;
    QFile file(path);
    if (!file.exists())
    {
        return true;
    }
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return false;
    }
    QTextStream stream(&file);
    QString line = stream.readLine().trimmed();
    file.close();
    if (line.isEmpty())
    {
        return true;
    }
    bool ok = false;
    int count = line.toInt(&ok);
    if (!ok || count < 0)
    {
        return false;
    }
    outCount = count;
    return true;
}

bool WalSyncer::writeCheckpointFile(const QString& path, int count)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate))
    {
        return false;
    }
    QTextStream stream(&file);
    stream << QString("%1").arg(count);
    stream.flush();
    file.close();
    return true;
}

/**
 * @brief 从checkpoint文件加载同步进度
 */
bool WalSyncer::loadCheckpoint()
{
    int count = 0;
    if (!readCheckpointFile(m_checkpointFile, count))
    {
        LOG_ERROR(QString("WalSyncer: 无法读取checkpoint: %1").arg(m_checkpointFile));
        m_syncedCount = 0;
        return false;
    }
    m_syncedCount = count;
    if (m_syncedCount > 0)
    {
        LOG_INFO(QString("WalSyncer: 加载checkpoint = %1").arg(m_syncedCount));
    }
    return true;
}

/**
 * @brief 保存同步进度到checkpoint文件
 */
bool WalSyncer::saveCheckpoint()
{
    if (!writeCheckpointFile(m_checkpointFile, m_syncedCount))
    {
        LOG_ERROR(QString("WalSyncer: 无法写入checkpoint文件: %1").arg(m_checkpointFile));
        return false;
    }
    emit checkpointUpdated(m_syncedCount);
    return true;
}

/**
 * @brief 在商用库中创建表
 *
 * 表结构：id（主键）+ WAL CREATE 中的用户列（按类型映射为 VARCHAR2/NUMBER/INT 等）。
 * 非整行 BLOB；行数据由 syncRecord 反序列化 Record 后按列 upsert。
 */
bool WalSyncer::createTableInDb(const QString& tableName, const QByteArray& colData)
{
    if (m_connector == NULL)
    {
        return false;
    }

    // 检查表是否已存在
    if (m_connector->tableExists(tableName))
    {
        LOG_DEBUG(QString("WalSyncer: 商用库表已存在: %1").arg(tableName));
        return true;
    }

    // 根据数据库类型和WAL中记录的列名构建表结构
    RdbmsType dbType = m_connector->dbType();
    QStringList columns;

    // 记录ID列（默认主键）
    if (dbType == RDBMS_ORACLE || dbType == RDBMS_DM)
    {
        columns.append("\"id\" VARCHAR2(256) PRIMARY KEY");
    }
    else
    {
        columns.append("id VARCHAR(256) PRIMARY KEY");
    }

    // 解析用户列定义（从WAL CREATE条目的data字段）
    // 格式：name:TYPE,name:TYPE,...（例如 name:STRING,age:INT）
    // 注意：跳过 id 列（由下面自动添加）
    QStringList userColumns;
    QStringList userTypes;
    if (!colData.isEmpty())
    {
        QString colStr = QString::fromUtf8(colData.constData(), colData.size());
        QStringList colDefs = colStr.split(",");
        for (int j = 0; j < colDefs.size(); ++j)
        {
            QString def = colDefs.at(j).trimmed();
            if (def.isEmpty()) continue;

            int colonPos = def.indexOf(':');
            QString colName, colType;
            if (colonPos != -1)
            {
                colName = def.left(colonPos).trimmed();
                colType = def.mid(colonPos + 1).trimmed();
            }
            else
            {
                colName = def;
                colType = QString("STRING");
            }

            // 跳过 id 列（大小写不敏感），由下面自动添加
            if (colName.compare("id", Qt::CaseInsensitive) == 0)
            {
                LOG_DEBUG(QString("createTableInDb: 跳过 id 列（系统自动生成）: %1").arg(colName));
                continue;
            }

            userColumns.append(colName);
            userTypes.append(colType);
        }
    }

    // 添加用户定义的列（根据类型选择SQL类型）
    for (int i = 0; i < userColumns.size(); ++i)
    {
        QString colName = userColumns.at(i);
        QString typeStr = (i < userTypes.size()) ? userTypes.at(i) : QString("STRING:256");
        QString sqlType;

        // 解析类型字符串：TYPE 或 TYPE:LENGTH（如 STRING:64, STRING:4000）
        QString baseType = typeStr;
        int typeLen = 256;  // 默认长度
        int typeColon = typeStr.indexOf(':');
        if (typeColon != -1)
        {
            baseType = typeStr.left(typeColon).trimmed().toUpper();
            bool ok = false;
            int parsedLen = typeStr.mid(typeColon + 1).trimmed().toInt(&ok);
            if (ok && parsedLen > 0)
            {
                typeLen = parsedLen;
            }
        }

        if (dbType == RDBMS_ORACLE || dbType == RDBMS_DM)
        {
            if (baseType == "INT" || baseType == "INTEGER")
                sqlType = "NUMBER";
            else if (baseType == "FLOAT" || baseType == "DOUBLE")
                sqlType = "NUMBER";
            else if (baseType == "TIMESTAMP")
                sqlType = "TIMESTAMP";
            else
                sqlType = QString("VARCHAR2(%1)").arg(typeLen);
        }
        else
        {
            if (baseType == "INT" || baseType == "INTEGER")
                sqlType = "INT";
            else if (baseType == "FLOAT" || baseType == "DOUBLE")
                sqlType = "DOUBLE";
            else if (baseType == "TIMESTAMP")
                sqlType = "TIMESTAMP";
            else
                sqlType = QString("VARCHAR(%1)").arg(typeLen);
        }

        // Oracle/DM 用双引号处理保留字（user/status等）
        if (dbType == RDBMS_ORACLE || dbType == RDBMS_DM)
        {
            columns.append(QString("\"%1\" %2").arg(colName).arg(sqlType));
        }
        else
        {
            columns.append(QString("%1 %2").arg(colName).arg(sqlType));
        }
    }

    bool ok = m_connector->createTable(tableName, columns);
    if (ok)
    {
        LOG_INFO(QString("WalSyncer: 商用库创建表成功 [%1]: %2")
                 .arg(m_connector->dbTypeName()).arg(tableName));
    }
    else
    {
        QString errText = m_connector->lastError();
        // 幂等：表已存在时当作成功
        bool alreadyExists = errText.contains("already exists", Qt::CaseInsensitive)
                          || errText.contains("名称已被使用", Qt::CaseInsensitive)
                          || errText.contains("Object", Qt::CaseInsensitive) && errText.contains("already exists", Qt::CaseInsensitive);
        if (alreadyExists)
        {
            LOG_WARN(QString("WalSyncer: 商用库表已存在（幂等）: %1").arg(tableName));
            return true;
        }
        LOG_ERROR(QString("WalSyncer: 商用库创建表失败: %1, err=%2")
                  .arg(tableName).arg(errText));
        return false;
    }

    return ok;
}

/**
 * @brief 在商用库中删除表
 */
bool WalSyncer::dropTableInDb(const QString& tableName)
{
    if (m_connector == NULL)
    {
        return false;
    }

    bool ok = m_connector->dropTable(tableName);
    if (ok)
    {
        LOG_INFO(QString("WalSyncer: 商用库删除表成功: %1").arg(tableName));
    }
    else
    {
        QString errText = m_connector->lastError();
        // 幂等：表不存在时当作成功
        bool notExists = errText.contains("does not exist", Qt::CaseInsensitive)
                        || errText.contains("Unknown table", Qt::CaseInsensitive)
                        || errText.contains("对象不存在", Qt::CaseInsensitive)
                        || errText.contains("table or view does not exist", Qt::CaseInsensitive)
                        || errText.contains("Invalid table or view name", Qt::CaseInsensitive);
        if (notExists)
        {
            LOG_WARN(QString("WalSyncer: 商用库表不存在（幂等）: %1").arg(tableName));
            return true;
        }
        LOG_ERROR(QString("WalSyncer: 商用库删除表失败: %1, err=%2")
                  .arg(tableName).arg(errText));
        return false;
    }

    return ok;
}

/**
 * @brief 向商用库同步一条记录
 *
 * 根据数据库类型选择幂等写入策略：
 * - Oracle/DM: MERGE INTO ... USING dual ... WHEN MATCHED THEN UPDATE ... WHEN NOT MATCHED THEN INSERT
 * - MySQL:     REPLACE INTO ... VALUES (...)
 */
bool WalSyncer::syncRecord(const QString& tableName,
                            const QString& recordId,
                            const QByteArray& data)
{
    if (m_connector == NULL || recordId.isEmpty())
    {
        return false;
    }

    // 反序列化 Record，提取所有字段值
    Record record;
    if (!record.fromByteArray(data))
    {
        LOG_ERROR(QString("WalSyncer: 反序列化记录失败: table=%1, id=%2")
                  .arg(tableName).arg(recordId));
        return false;
    }

    QVariantMap fields = record.getFields();
    fields.insert("id", QVariant(recordId));  // 确保 id 在字段映射中

    // 按列值 upsert 到商用库（跨线程安全，QSqlQuery 在 DbConnector 内部创建）
    return m_connector->executeUpsertFields(tableName, fields);
}
