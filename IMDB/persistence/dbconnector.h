/**
 * @file dbconnector.h
 * @brief 数据库连接封装头文件
 * @author Alex (Engineer)
 * @date 2024
 */

#ifndef DBCONNECTOR_H
#define DBCONNECTOR_H

#include <QObject>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QMutex>

/**
 * @brief 商用数据库类型枚举
 */
enum RdbmsType
{
    RDBMS_ORACLE = 0,   ///< Oracle（默认）
    RDBMS_DM     = 1,   ///< 达梦
    RDBMS_MYSQL  = 2    ///< MySQL
};

/**
 * @brief 数据库连接封装类
 * 
 * 封装QSqlDatabase，提供以下功能：
 * - 连接管理（自动重连）
 * - SQL执行
 * - 事务支持
 * - 线程安全
 */
class DbConnector : public QObject
{
    Q_OBJECT

public:
    /**
     * @brief 构造函数
     * @param connectionName 连接名称
     * @param parent 父对象
     */
    explicit DbConnector(const QString& connectionName = "simpleimdb",
                         QObject* parent = NULL);

    /**
     * @brief 析构函数
     */
    ~DbConnector();

    /**
     * @brief 打开数据库连接
     * @param dbPath 数据库文件路径（SQLite时使用）或连接名
     * @param type 数据库类型（默认Oracle）
     * @param host 主机地址（Oracle/DM/MySQL使用）
     * @param port 端口号（Oracle/DM/MySQL使用）
     * @param user 用户名（Oracle/DM/MySQL使用）
     * @param password 密码（Oracle/DM/MySQL使用）
     * @param dbName 数据库名/SID/服务名（Oracle/DM/MySQL使用）
     * @return 是否打开成功
     */
    bool open(const QString& dbPath,
              RdbmsType type = RDBMS_ORACLE,
              const QString& host = QString(),
              int port = 0,
              const QString& user = QString(),
              const QString& password = QString(),
              const QString& dbName = QString());

    /**
     * @brief 关闭数据库连接
     */
    void close();

    /**
     * @brief 获取当前数据库类型
     * @return 数据库类型
     */
    RdbmsType dbType() const;

    /**
     * @brief 获取数据库类型的可读名称
     * @return 类型名称（"Oracle"/"DM"/"MySQL"）
     */
    QString dbTypeName() const;

    /**
     * @brief 检查连接是否打开
     * @return 是否打开
     */
    bool isOpen() const;

    /**
     * @brief 确保商用库连接可用（探测 + 断线重连）
     * @return 是否可执行 SQL
     */
    bool ensureConnection();

    /**
     * @brief 执行SQL查询（SELECT）
     * @param sql SQL语句
     * @param query [输出] QSqlQuery对象
     * @return 是否执行成功
     */
    bool executeQuery(const QString& sql, QSqlQuery& query);

    /**
     * @brief 执行SQL语句（INSERT/UPDATE/DELETE）
     * @param sql SQL语句
     * @return 是否执行成功
     */
    bool executeNonQuery(const QString& sql);

    /**
     * @brief 幂等写入一条记录（根据数据库类型选择 MERGE 或 REPLACE）
     * @param tableName 表名
     * @param recordId 记录ID
     * @param data 序列化的记录数据
     * @return 是否执行成功
     *
     * 此方法内部创建 QSqlQuery（关联 m_database），
     * 因此可在任意线程中调用（不依赖调用方的数据库上下文）。
     */
    bool executeUpsert(const QString& tableName,
                       const QString& recordId,
                       const QByteArray& data);

    /**
     * @brief 按ID删除一条记录（跨线程安全）
     * @param tableName 表名
     * @param recordId 记录ID
     * @return 是否执行成功
     */
    bool executeDeleteById(const QString& tableName,
                           const QString& recordId);

    /**
     * @brief 按列值映射幂等写入（跨线程安全）
     * @param tableName 表名
     * @param fields 列→值映射（必须包含 "id"）
     * @return 是否执行成功
     */
    bool executeUpsertFields(const QString& tableName,
                             const QVariantMap& fields);

    // ===== 商用库 → 内存库恢复 =====

    /**
     * @brief 列出商用库中所有用户表
     * @param tables [输出] 表名列表
     * @return 是否成功
     */
    bool listTables(QStringList& tables);

    /**
     * @brief 获取表的列名列表
     * @param tableName 表名
     * @param columns [输出] 列名列表（按列顺序排列）
     * @return 是否成功
     */
    bool getColumnNames(const QString& tableName, QStringList& columns);

    /**
     * @brief 获取表的所有行数据
     * @param tableName 表名
     * @param columnNames 列名列表（SELECT时指定顺序）
     * @param rows [输出] 行数据（QVariantMap列表）
     * @return 是否成功
     */
    bool fetchAllRows(const QString& tableName,
                      const QStringList& columnNames,
                      QList<QVariantMap>& rows);

    /**
     * @brief 准备SQL语句
     * @param sql SQL语句
     * @param query [输出] QSqlQuery对象
     * @return 是否准备成功
     */
    bool prepareStatement(const QString& sql, QSqlQuery& query);

    /**
     * @brief 开始事务
     * @return 是否成功
     */
    bool beginTransaction();

    /**
     * @brief 提交事务
     * @return 是否成功
     */
    bool commitTransaction();

    /**
     * @brief 回滚事务
     * @return 是否成功
     */
    bool rollbackTransaction();

    /**
     * @brief 获取最后一个错误
     * @return 错误信息
     */
    QString lastError() const;

    /**
     * @brief 检查表是否存在
     * @param tableName 表名
     * @return 是否存在
     */
    bool tableExists(const QString& tableName);

    /**
     * @brief 创建表
     * @param tableName 表名
     * @param columns 列定义（列名 类型）
     * @return 是否创建成功
     */
    bool createTable(const QString& tableName, const QStringList& columns);

    /**
     * @brief 删除表
     * @param tableName 表名
     * @return 是否删除成功
     */
    bool dropTable(const QString& tableName);

private:
    /**
     * @brief 检查并重新连接（调用方须已持有 m_mutex）
     * @return 是否连接成功
     */
    bool checkAndReconnect();

    /**
     * @brief 用已保存参数建立连接（调用方须已持有 m_mutex）
     */
    bool setupConnectionUnlocked();

    /**
     * @brief 探测连接是否仍可用（调用方须已持有 m_mutex）
     */
    bool pingConnectionUnlocked();

    /**
     * @brief 关闭并重建连接（调用方须已持有 m_mutex）
     */
    bool forceReconnectUnlocked();

    /**
     * @brief 标记连接失效，便于下次重连（调用方须已持有 m_mutex）
     */
    void invalidateConnectionUnlocked();

private:
    QString         m_connectionName;  ///< 连接名称
    QSqlDatabase   m_database;        ///< 数据库连接
    RdbmsType      m_dbType;          ///< 数据库类型
    QString         m_host;           ///< 上次 open 的主机
    int             m_port;           ///< 上次 open 的端口
    QString         m_user;           ///< 上次 open 的用户名
    QString         m_password;       ///< 上次 open 的密码
    QString         m_dbName;         ///< 上次 open 的库名/SID
    QString         m_dbPath;         ///< 上次 open 的路径参数
    bool            m_connParamsSaved;///< 是否已保存连接参数
    mutable QMutex m_mutex;          ///< 互斥锁（线程安全）

    // 禁用拷贝
    DbConnector(const DbConnector&);
    DbConnector& operator=(const DbConnector&);
};

#endif // DBCONNECTOR_H
