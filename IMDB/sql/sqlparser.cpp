/**
 * @file sqlparser.cpp
 * @brief SQL解析器实现
 * @author Alex (Engineer)
 * @date 2024
 */

#include "sqlparser.h"
#include "common/utils.h"
#include <QRegExp>

/**
 * @brief 构造函数
 */
SqlParser::SqlParser(QObject* parent)
    : QObject(parent)
{
}

/**
 * @brief 析构函数
 */
SqlParser::~SqlParser()
{
}

/**
 * @brief 解析SQL语句
 */
bool SqlParser::parse(const QString& sql, SqlQuery& query, QString& errorMsg) const
{
    // 清空查询
    query.clear();
    
    // 检查SQL是否为空
    if (sql.isEmpty())
    {
        errorMsg = "SQL statement is empty";
        return false;
    }
    
    // 转换为大写，用于识别命令
    QString sqlUpper = sql.trimmed().toUpper();
    
    // 根据前缀判断SQL类型
    if (sqlUpper.startsWith("INSERT"))
    {
        return parseInsert(sql, query, errorMsg);
    }
    else if (sqlUpper.startsWith("SELECT"))
    {
        return parseSelect(sql, query, errorMsg);
    }
    else if (sqlUpper.startsWith("UPDATE"))
    {
        return parseUpdate(sql, query, errorMsg);
    }
    else if (sqlUpper.startsWith("DELETE"))
    {
        return parseDelete(sql, query, errorMsg);
    }
    else if (sqlUpper.startsWith("CREATE"))
    {
        return parseCreate(sql, query, errorMsg);
    }
    else if (sqlUpper.startsWith("DROP"))
    {
        return parseDrop(sql, query, errorMsg);
    }
    else if (sqlUpper.startsWith("SHOW"))
    {
        return parseShow(query, errorMsg);
    }
    else
    {
        errorMsg = QString("Unsupported SQL statement: %1").arg(sqlUpper.left(20));
        return false;
    }
}

/**
 * @brief 解析INSERT语句
 * 
 * 语法: INSERT INTO table (col1, col2) VALUES (val1, val2)
 */
bool SqlParser::parseInsert(const QString& sql, SqlQuery& query, QString& errorMsg) const
{
    query.operation = SQL_INSERT;
    
    QString sqlCopy = sql.trimmed();
    
    // 查找 INSERT INTO
    int intoPos = sqlCopy.toUpper().indexOf("INTO");
    if (intoPos == -1)
    {
        errorMsg = "Invalid INSERT statement: missing INTO";
        return false;
    }
    
    // 提取表名
    int tableNameStart = intoPos + 4;  // "INTO" 长度为4
    int tableNameEnd = sqlCopy.indexOf('(', tableNameStart);
    
    if (tableNameEnd == -1)
    {
        errorMsg = "Invalid INSERT statement: missing columns";
        return false;
    }
    
    query.tableName = trim(sqlCopy.mid(tableNameStart, tableNameEnd - tableNameStart));
    
    if (query.tableName.isEmpty())
    {
        errorMsg = "Table name is empty";
        return false;
    }
    
    // 提取列名
    int columnsEnd = 0;
    QString columnsStr = extractParentheses(sqlCopy, tableNameEnd, columnsEnd);
    query.columns = splitParameters(columnsStr);
    
    // 查找 VALUES
    int valuesPos = sqlCopy.toUpper().indexOf("VALUES", columnsEnd);
    if (valuesPos == -1)
    {
        errorMsg = "Invalid INSERT statement: missing VALUES";
        return false;
    }
    
    // 提取值：先找到 VALUES 后面的 '(' 位置
    int parenPos = sqlCopy.indexOf('(', valuesPos + 6);
    if (parenPos == -1)
    {
        errorMsg = "Invalid INSERT statement: missing value parentheses";
        return false;
    }

    int valuesEnd = 0;
    QString valuesStr = extractParentheses(sqlCopy, parenPos, valuesEnd);

    // 将值转换为QVariantList，并剥离单引号
    QStringList valueList = splitParameters(valuesStr);
    for (int i = 0; i < valueList.size(); ++i)
    {
        QString val = valueList.at(i);
        // 剥离首尾单引号（与 WHERE 子句的 parseWhereClause 行为一致）
        if (val.length() >= 2 && val.startsWith('\'') && val.endsWith('\''))
        {
            val = val.mid(1, val.length() - 2);
        }
        query.values.append(QVariant(val));
    }
    
    return true;
}

/**
 * @brief 解析SELECT语句
 * 
 * 语法: SELECT * FROM table [WHERE col1=val1]
 */
bool SqlParser::parseSelect(const QString& sql, SqlQuery& query, QString& errorMsg) const
{
    query.operation = SQL_SELECT;
    
    QString sqlCopy = sql.trimmed();
    
    // 查找 SELECT 和 FROM
    int fromPos = sqlCopy.toUpper().indexOf("FROM");
    if (fromPos == -1)
    {
        errorMsg = "Invalid SELECT statement: missing FROM";
        return false;
    }
    
    // 提取列名（SELECT 和 FROM 之间）
    int selectPos = sqlCopy.toUpper().indexOf("SELECT");
    QString columnsStr = sqlCopy.mid(selectPos + 6, fromPos - selectPos - 6);
    
    if (columnsStr.trimmed() == "*")
    {
        query.columns.clear();  // 空列表表示所有列
    }
    else
    {
        query.columns = splitParameters(columnsStr);
    }
    
    // 提取表名
    int tableNameStart = fromPos + 4;  // "FROM" 长度为4
    int tableNameEnd = sqlCopy.indexOf("WHERE", tableNameStart, Qt::CaseInsensitive);
    
    if (tableNameEnd == -1)
    {
        tableNameEnd = sqlCopy.length();
    }
    
    query.tableName = trim(sqlCopy.mid(tableNameStart, tableNameEnd - tableNameStart));
    
    if (query.tableName.isEmpty())
    {
        errorMsg = "Table name is empty";
        return false;
    }
    
    // 提取WHERE子句
    int wherePos = sqlCopy.toUpper().indexOf("WHERE");
    if (wherePos != -1)
    {
        query.whereClause = sqlCopy.mid(wherePos + 5).trimmed();
    }
    
    return true;
}

/**
 * @brief 解析UPDATE语句
 * 
 * 语法: UPDATE table SET col1=val1 [WHERE col2=val2]
 */
bool SqlParser::parseUpdate(const QString& sql, SqlQuery& query, QString& errorMsg) const
{
    query.operation = SQL_UPDATE;
    
    QString sqlCopy = sql.trimmed();
    
    // 查找 UPDATE 和 SET
    int setPos = sqlCopy.toUpper().indexOf("SET");
    if (setPos == -1)
    {
        errorMsg = "Invalid UPDATE statement: missing SET";
        return false;
    }
    
    // 提取表名
    int updatePos = sqlCopy.toUpper().indexOf("UPDATE");
    query.tableName = trim(sqlCopy.mid(updatePos + 6, setPos - updatePos - 6));
    
    if (query.tableName.isEmpty())
    {
        errorMsg = "Table name is empty";
        return false;
    }
    
    // 提取SET子句
    int setValueStart = setPos + 3;  // "SET" 长度为3
    int wherePos = sqlCopy.toUpper().indexOf("WHERE");
    
    QString setValueStr;
    if (wherePos == -1)
    {
        setValueStr = sqlCopy.mid(setValueStart).trimmed();
    }
    else
    {
        setValueStr = sqlCopy.mid(setValueStart, wherePos - setValueStart).trimmed();
        query.whereClause = sqlCopy.mid(wherePos + 5).trimmed();
    }
    
    // 解析 SET 子句（col1=val1, col2=val2）
    QStringList setParts = splitParameters(setValueStr);
    for (int i = 0; i < setParts.size(); ++i)
    {
        QString part = setParts.at(i);
        int eqPos = part.indexOf('=');
        
        if (eqPos != -1)
        {
            QString column = trim(part.left(eqPos));
            QString value = trim(part.mid(eqPos + 1));

            // 剥离首尾单引号
            if (value.length() >= 2 && value.startsWith('\'') && value.endsWith('\''))
            {
                value = value.mid(1, value.length() - 2);
            }

            query.columns.append(column);
            query.values.append(QVariant(value));
        }
    }
    
    return true;
}

/**
 * @brief 解析DELETE语句
 * 
 * 语法: DELETE FROM table [WHERE col1=val1]
 */
bool SqlParser::parseDelete(const QString& sql, SqlQuery& query, QString& errorMsg) const
{
    query.operation = SQL_DELETE;
    
    QString sqlCopy = sql.trimmed();
    
    // 查找 DELETE FROM
    int fromPos = sqlCopy.toUpper().indexOf("FROM");
    if (fromPos == -1)
    {
        errorMsg = "Invalid DELETE statement: missing FROM";
        return false;
    }
    
    // 提取表名
    int tableNameStart = fromPos + 4;  // "FROM" 长度为4
    int wherePos = sqlCopy.toUpper().indexOf("WHERE");
    
    int tableNameEnd;
    if (wherePos == -1)
    {
        tableNameEnd = sqlCopy.length();
    }
    else
    {
        tableNameEnd = wherePos;
    }
    
    query.tableName = trim(sqlCopy.mid(tableNameStart, tableNameEnd - tableNameStart));
    
    if (query.tableName.isEmpty())
    {
        errorMsg = "Table name is empty";
        return false;
    }
    
    // 提取WHERE子句
    if (wherePos != -1)
    {
        query.whereClause = sqlCopy.mid(wherePos + 5).trimmed();
    }
    
    return true;
}

/**
 * @brief 解析CREATE TABLE语句
 * 
 * 语法: CREATE TABLE table (col1, col2, ...)
 */
bool SqlParser::parseCreate(const QString& sql, SqlQuery& query, QString& errorMsg) const
{
    query.operation = SQL_CREATE;
    
    QString sqlCopy = sql.trimmed();
    
    // 查找 CREATE TABLE
    int tablePos = sqlCopy.toUpper().indexOf("TABLE");
    if (tablePos == -1)
    {
        errorMsg = "Invalid CREATE statement: missing TABLE";
        return false;
    }
    
    // 提取表名
    int tableNameStart = tablePos + 5;  // "TABLE" 长度为5
    int tableNameEnd = sqlCopy.indexOf('(', tableNameStart);
    
    if (tableNameEnd == -1)
    {
        // 没有列定义，表名到字符串末尾
        tableNameEnd = sqlCopy.length();
    }
    
    query.tableName = trim(sqlCopy.mid(tableNameStart, tableNameEnd - tableNameStart));
    
    if (query.tableName.isEmpty())
    {
        errorMsg = "Table name is empty";
        return false;
    }
    
    // 提取列定义（如果有）
    if (tableNameEnd < sqlCopy.length() && sqlCopy.at(tableNameEnd) == '(')
    {
        int columnsEnd = 0;
        QString columnsStr = extractParentheses(sqlCopy, tableNameEnd, columnsEnd);
        query.columns = splitParameters(columnsStr);
    }
    
    return true;
}

/**
 * @brief 解析DROP TABLE语句
 * 
 * 语法: DROP TABLE table
 */
bool SqlParser::parseDrop(const QString& sql, SqlQuery& query, QString& errorMsg) const
{
    query.operation = SQL_DROP;
    
    QString sqlCopy = sql.trimmed();
    
    // 查找 DROP TABLE
    int tablePos = sqlCopy.toUpper().indexOf("TABLE");
    if (tablePos == -1)
    {
        errorMsg = "Invalid DROP statement: missing TABLE";
        return false;
    }
    
    // 提取表名
    int tableNameStart = tablePos + 5;  // "TABLE" 长度为5
    query.tableName = trim(sqlCopy.mid(tableNameStart));
    
    if (query.tableName.isEmpty())
    {
        errorMsg = "Table name is empty";
        return false;
    }
    
    return true;
}

/**
 * @brief 解析SHOW TABLES语句
 * 
 * 语法: SHOW TABLES
 */
bool SqlParser::parseShow(SqlQuery& query, QString& errorMsg) const
{
    Q_UNUSED(errorMsg);
    
    query.operation = SQL_SHOW;
    query.tableName = "";  // SHOW TABLES 不需要表名
    
    return true;
}

/**
 * @brief 提取括号中的内容
 */
QString SqlParser::extractParentheses(const QString& sql, int startPos, int& endPos) const
{
    int parenCount = 0;
    int pos = startPos;
    
    // 跳过开始的 '('
    if (sql.at(pos) == '(')
    {
        ++pos;
    }
    
    int contentStart = pos;
    
    while (pos < sql.length())
    {
        QChar ch = sql.at(pos);
        
        if (ch == '(')
        {
            ++parenCount;
        }
        else if (ch == ')')
        {
            if (parenCount == 0)
            {
                endPos = pos;
                return sql.mid(contentStart, endPos - contentStart);
            }
            --parenCount;
        }
        
        ++pos;
    }
    
    // 没有找到结束的 ')'
    endPos = sql.length();
    return sql.mid(contentStart);
}

/**
 * @brief 分割参数字符串
 * 
 * 处理逗号分隔的参数，支持引号
 */
QStringList SqlParser::splitParameters(const QString& params) const
{
    QStringList result;
    QString current;
    bool inQuotes = false;
    
    for (int i = 0; i < params.length(); ++i)
    {
        QChar ch = params.at(i);
        
        if (ch == '\'')
        {
            inQuotes = !inQuotes;
            current += ch;
        }
        else if (ch == ',' && !inQuotes)
        {
            result.append(trim(current));
            current.clear();
        }
        else
        {
            current += ch;
        }
    }
    
    if (!current.isEmpty())
    {
        result.append(trim(current));
    }
    
    return result;
}

/**
 * @brief 去除字符串两端的空格
 */
QString SqlParser::trim(const QString& str) const
{
    return str.trimmed();
}
