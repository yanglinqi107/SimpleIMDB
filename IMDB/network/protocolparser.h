/**
 * @file protocolparser.h
 * @brief 管道协议解析器 - 替代 SQL 解析的结构化命令协议
 * @author SimpleIMDB Team
 * @date 2024
 *
 * 协议格式（管道分隔 |）：
 *   CREATE|table_name|col1|col2|...
 *   SET_PK|table_name|pk_column
 *   CREATE_INDEX|table_name|col
 *   INSERT|table_name|col1=val1|col2=val2|...
 *   UPDATE_OR_INSERT|table_name|col1=val1|col2=val2|...
 *   DELETE|table_name|col1=val1
 *   DELETE_RANGE|table_name|col|from_val|to_val
 *   SELECT|table_name|col1=val1
 *   SELECT_RANGE|table_name|col|from_val|to_val
 *   SELECT_ALL|table_name
 *   DROP|table_name
 *   SHOW_TABLES
 *
 * 响应格式：
 *   +OK|message
 *   +ROWS|count
 *   |col1=val1|col2=val2|...    (数据行)
 *   +END
 *   -ERR|code|message
 */

#ifndef PROTOCOLPARSER_H
#define PROTOCOLPARSER_H

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>

/**
 * @brief 协议命令类型
 */
enum ProtoCommand
{
    PCMD_UNKNOWN          = 0,
    PCMD_CREATE           = 1,   ///< 创建表
    PCMD_SET_PK           = 2,   ///< 设置主键
    PCMD_CREATE_INDEX     = 3,   ///< 创建索引
    PCMD_INSERT           = 4,   ///< 插入
    PCMD_UPDATE_OR_INSERT = 5,   ///< 存在则更新否则插入
    PCMD_DELETE           = 6,   ///< 条件删除
    PCMD_DELETE_RANGE     = 7,   ///< 范围删除
    PCMD_SELECT           = 8,   ///< 条件查询
    PCMD_SELECT_RANGE     = 9,   ///< 范围查询
    PCMD_SELECT_ALL       = 10,  ///< 全表查询
    PCMD_DROP             = 11,  ///< 删除表
    PCMD_SHOW_TABLES      = 12,  ///< 列出所有表
    PCMD_LOAD_FROM_DB     = 13,  ///< 从商用库加载表数据
    PCMD_SELECT_IN        = 14,  ///< IN 集合查询
    PCMD_DELETE_IN        = 15,  ///< IN 集合删除
    PCMD_DESC             = 16,  ///< 查看表结构（列名+类型）
    PCMD_UPDATE            = 17   ///< 条件更新（支持 WHERE 子句）
};

/**
 * @brief 解析后的协议命令
 */
struct ProtoRequest
{
    ProtoCommand  command;               ///< 命令类型
    QString       tableName;             ///< 表名
    QVariantMap   fields;               ///< 字段映射 (col=val)，用于 WHERE 条件
    QVariantMap   setFields;             ///< SET 子句的字段（UPDATE 专用）
    QStringList   createColumns;         ///< CREATE 时的列名列表
    QStringList   createTypes;           ///< CREATE 时的列类型列表（与createColumns一一对应）
    QString       pkColumn;             ///< 主键列名
    QString       indexColumn;          ///< 索引列名
    QString       rangeColumn;          ///< 范围查询/删除的列名
    QString       rangeFrom;            ///< 范围起始值
    QString       rangeTo;              ///< 范围结束值
    QStringList   inValues;             ///< IN 查询的值列表
    bool          hasError;             ///< 是否有解析错误
    QString       errorMsg;             ///< 错误消息

    ProtoRequest() : command(PCMD_UNKNOWN), hasError(false) {}
};

/**
 * @brief 管道协议解析器
 */
class ProtocolParser
{
public:
    /**
     * @brief 解析协议命令
     * @param line 原始输入行
     * @return 解析后的请求
     */
    static ProtoRequest parse(const QString& line);

    /**
     * @brief 检测是否为管道协议格式
     * @param line 原始输入行
     * @return 是否管道协议
     *
     * 判断标准：首字段是已知命令名，且包含 | 分隔符
     */
    static bool isProtocol(const QString& line);

    /**
     * @brief 解析 key=value 字段
     * @param part 单个字段（可能包含 =）
     * @param key [输出] 键
     * @param value [输出] 值
     * @return 是否为有效 key=value
     */
    static bool parseField(const QString& part, QString& key, QString& value);

    /**
     * @brief 命令名 → 命令类型
     */
    static ProtoCommand commandFromName(const QString& name);

    /**
     * @brief 命令类型 → 命令名
     */
    static QString commandName(ProtoCommand cmd);
};

#endif // PROTOCOLPARSER_H
