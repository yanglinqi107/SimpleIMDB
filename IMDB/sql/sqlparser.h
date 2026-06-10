/**
 * @file sqlparser.h
 * @brief SQL解析器头文件
 * @author Alex (Engineer)
 * @date 2024
 */

#ifndef SQLPARSER_H
#define SQLPARSER_H

#include <QObject>
#include <QString>
#include <QStringList>
#include "sql/query.h"

/**
 * @brief SQL解析器类
 * 
 * 解析SQL语句，转换为SqlQuery结构体。
 * 支持简化的SQL语法：
 * - INSERT INTO table (col1, col2) VALUES (val1, val2)
 * - SELECT * FROM table [WHERE col1=val1]
 * - UPDATE table SET col1=val1 [WHERE col2=val2]
 * - DELETE FROM table [WHERE col1=val1]
 * - CREATE TABLE table (col1, col2, ...)
 * - DROP TABLE table
 * - SHOW TABLES
 */
class SqlParser : public QObject
{
    Q_OBJECT

public:
    /**
     * @brief 构造函数
     * @param parent 父对象
     */
    explicit SqlParser(QObject* parent = NULL);

    /**
     * @brief 析构函数
     */
    ~SqlParser();

    /**
     * @brief 解析SQL语句
     * @param sql SQL语句字符串
     * @param query [输出] 解析后的SqlQuery结构体
     * @param errorMsg [输出] 错误消息
     * @return 是否解析成功
     */
    bool parse(const QString& sql, SqlQuery& query, QString& errorMsg) const;

    /**
     * @brief 解析INSERT语句
     * @param sql SQL语句（已转换为大写）
     * @param query [输出] 解析后的SqlQuery结构体
     * @param errorMsg [输出] 错误消息
     * @return 是否解析成功
     */
    bool parseInsert(const QString& sql, SqlQuery& query, QString& errorMsg) const;

    /**
     * @brief 解析SELECT语句
     * @param sql SQL语句（已转换为大写）
     * @param query [输出] 解析后的SqlQuery结构体
     * @param errorMsg [输出] 错误消息
     * @return 是否解析成功
     */
    bool parseSelect(const QString& sql, SqlQuery& query, QString& errorMsg) const;

    /**
     * @brief 解析UPDATE语句
     * @param sql SQL语句（已转换为大写）
     * @param query [输出] 解析后的SqlQuery结构体
     * @param errorMsg [输出] 错误消息
     * @return 是否解析成功
     */
    bool parseUpdate(const QString& sql, SqlQuery& query, QString& errorMsg) const;

    /**
     * @brief 解析DELETE语句
     * @param sql SQL语句（已转换为大写）
     * @param query [输出] 解析后的SqlQuery结构体
     * @param errorMsg [输出] 错误消息
     * @return 是否解析成功
     */
    bool parseDelete(const QString& sql, SqlQuery& query, QString& errorMsg) const;

    /**
     * @brief 解析CREATE TABLE语句
     * @param sql SQL语句（已转换为大写）
     * @param query [输出] 解析后的SqlQuery结构体
     * @param errorMsg [输出] 错误消息
     * @return 是否解析成功
     */
    bool parseCreate(const QString& sql, SqlQuery& query, QString& errorMsg) const;

    /**
     * @brief 解析DROP TABLE语句
     * @param sql SQL语句（已转换为大写）
     * @param query [输出] 解析后的SqlQuery结构体
     * @param errorMsg [输出] 错误消息
     * @return 是否解析成功
     */
    bool parseDrop(const QString& sql, SqlQuery& query, QString& errorMsg) const;

    /**
     * @brief 解析SHOW TABLES语句
     * @param query [输出] 解析后的SqlQuery结构体
     * @param errorMsg [输出] 错误消息
     * @return 是否解析成功
     */
    bool parseShow(SqlQuery& query, QString& errorMsg) const;

private:
    /**
     * @brief 提取括号中的内容
     * @param sql SQL语句
     * @param startPos 起始位置
     * @param endPos [输出] 结束位置
     * @return 括号中的内容
     */
    QString extractParentheses(const QString& sql, int startPos, int& endPos) const;

    /**
     * @brief 分割参数字符串
     * @param params 参数字符串
     * @return 参数列表
     */
    QStringList splitParameters(const QString& params) const;

    /**
     * @brief 去除字符串两端的空格
     * @param str 输入字符串
     * @return 去除空格后的字符串
     */
    QString trim(const QString& str) const;
};

#endif // SQLPARSER_H
