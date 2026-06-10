/**
 * @file query.h
 * @brief SQL查询相关数据结构头文件
 * @author Alex (Engineer)
 * @date 2024
 */

#ifndef QUERY_H
#define QUERY_H

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QHash>
#include "common/datatypes.h"

/**
 * @brief SQL操作类型枚举
 */
enum SqlOperation
{
    SQL_UNKNOWN = 0,    ///< 未知操作
    SQL_INSERT  = 1,    ///< INSERT操作
    SQL_SELECT  = 2,    ///< SELECT操作
    SQL_UPDATE  = 3,    ///< UPDATE操作
    SQL_DELETE  = 4,    ///< DELETE操作
    SQL_CREATE  = 5,    ///< CREATE TABLE操作
    SQL_DROP    = 6,    ///< DROP TABLE操作
    SQL_SHOW    = 7     ///< SHOW TABLES操作
};

/**
 * @brief SQL查询结构体
 * 
 * 封装解析后的SQL查询信息
 */
struct SqlQuery
{
    SqlOperation   operation;    ///< SQL操作类型
    QString        tableName;    ///< 表名
    QStringList    columns;     ///< 列名列表
    QVariantList   values;      ///< 值列表（INSERT/UPDATE用）
    QString        whereClause;  ///< WHERE子句
    QStringList    orderBy;     ///< ORDER BY子句
    int            limit;        ///< LIMIT子句（-1表示无限制）

    /**
     * @brief 默认构造函数
     */
    SqlQuery()
        : operation(SQL_UNKNOWN)
        , limit(-1)
    {
    }

    /**
     * @brief 清空查询
     */
    void clear()
    {
        operation = SQL_UNKNOWN;
        tableName.clear();
        columns.clear();
        values.clear();
        whereClause.clear();
        orderBy.clear();
        limit = -1;
    }
};

/**
 * @brief SQL结果结构体
 * 
 * 封装SQL查询的执行结果
 */
struct SqlResult
{
    bool           success;      ///< 是否成功
    int            errorCode;    ///< 错误码（0表示成功）
    QString        errorMessage; ///< 错误消息
    QString        message;      ///< 成功消息
    QVariantMapList rows;       ///< 结果行（SELECT用）
    int            affectedRows; ///< 受影响的行数（INSERT/UPDATE/DELETE用）

    /**
     * @brief 默认构造函数
     */
    SqlResult()
        : success(false)
        , errorCode(0)
        , affectedRows(0)
    {
    }

    /**
     * @brief 设置为成功结果
     * @param msg 成功消息
     */
    void setSuccess(const QString& msg = QString())
    {
        success = true;
        errorCode = 0;
        errorMessage.clear();
        message = msg;
    }

    /**
     * @brief 设置为失败结果
     * @param code 错误码
     * @param msg 错误消息
     */
    void setError(int code, const QString& msg)
    {
        success = false;
        errorCode = code;
        errorMessage = msg;
        message.clear();
    }

    /**
     * @brief 清空结果
     */
    void clear()
    {
        success = false;
        errorCode = 0;
        errorMessage.clear();
        message.clear();
        rows.clear();
        affectedRows = 0;
    }
};

/**
 * @brief SqlQuery和SqlResult的辅助函数
 */
class SqlHelper
{
public:
    /**
     * @brief 操作类型转字符串
     * @param op 操作类型
     * @return 字符串表示
     */
    static QString operationToString(SqlOperation op);

    /**
     * @brief 字符串转操作类型
     * @param str 操作字符串
     * @return 操作类型
     */
    static SqlOperation stringToOperation(const QString& str);
};

#endif // QUERY_H
