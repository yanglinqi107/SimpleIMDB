/**
 * @file query.cpp
 * @brief SQL查询相关数据结构实现
 * @author Alex (Engineer)
 * @date 2024
 */

#include "query.h"

/**
 * @brief 操作类型转字符串
 * @param op 操作类型
 * @return 字符串表示
 */
QString SqlHelper::operationToString(SqlOperation op)
{
    switch (op)
    {
    case SQL_INSERT:
        return "INSERT";
    case SQL_SELECT:
        return "SELECT";
    case SQL_UPDATE:
        return "UPDATE";
    case SQL_DELETE:
        return "DELETE";
    case SQL_CREATE:
        return "CREATE";
    case SQL_DROP:
        return "DROP";
    case SQL_SHOW:
        return "SHOW";
    case SQL_UNKNOWN:
    default:
        return "UNKNOWN";
    }
}

/**
 * @brief 字符串转操作类型
 * @param str 操作字符串
 * @return 操作类型
 */
SqlOperation SqlHelper::stringToOperation(const QString& str)
{
    QString upper = str.toUpper();
    
    if (upper == "INSERT")
    {
        return SQL_INSERT;
    }
    else if (upper == "SELECT")
    {
        return SQL_SELECT;
    }
    else if (upper == "UPDATE")
    {
        return SQL_UPDATE;
    }
    else if (upper == "DELETE")
    {
        return SQL_DELETE;
    }
    else if (upper == "CREATE")
    {
        return SQL_CREATE;
    }
    else if (upper == "DROP")
    {
        return SQL_DROP;
    }
    else if (upper == "SHOW")
    {
        return SQL_SHOW;
    }
    else
    {
        return SQL_UNKNOWN;
    }
}
