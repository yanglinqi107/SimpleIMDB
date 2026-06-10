/**
 * @file protocol.h
 * @brief 协议解析头文件
 * @author Alex (Engineer)
 * @date 2024
 */

#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <QObject>
#include <QString>
#include <QStringList>
#include <QHash>

/**
 * @brief 协议命令枚举
 */
enum ProtocolCommand
{
    CMD_UNKNOWN = 0,    ///< 未知命令
    CMD_INSERT  = 1,    ///< INSERT命令
    CMD_SELECT  = 2,    ///< SELECT命令
    CMD_UPDATE  = 3,    ///< UPDATE命令
    CMD_DELETE  = 4,    ///< DELETE命令
    CMD_CREATE  = 5,    ///< CREATE命令
    CMD_DROP    = 6,    ///< DROP命令
    CMD_SHOW    = 7,    ///< SHOW命令
    CMD_PING    = 8,    ///< PING命令（心跳）
    CMD_QUIT    = 9     ///< QUIT命令（断开连接）
};

/**
 * @brief 协议解析类
 * 
 * 解析SimpleIMDB自定义协议，协议格式：
 * - 请求: COMMAND|table|columns|values\n
 * - 响应: OK|message\n 或 ERROR|code|message\n
 * 
 * 示例：
 * - INSERT|users|name,age|John,25
 * - SELECT|users|name,age|WHERE id=1
 * - OK|Insert successful
 * - ERROR|301|Table not found
 */
class Protocol : public QObject
{
    Q_OBJECT

public:
    /**
     * @brief 构造函数
     * @param parent 父对象
     */
    explicit Protocol(QObject* parent = NULL);

    /**
     * @brief 析构函数
     */
    ~Protocol();

    /**
     * @brief 解析请求协议
     * @param data 原始数据
     * @param command [输出] 命令类型
     * @param tableName [输出] 表名
     * @param columns [输出] 列名列表
     * @param values [输出] 值列表
     * @param errorMsg [输出] 错误消息
     * @return 是否解析成功
     */
    static bool parseRequest(const QString& data,
                            ProtocolCommand& command,
                            QString& tableName,
                            QStringList& columns,
                            QStringList& values,
                            QString& errorMsg);

    /**
     * @brief 构建请求协议
     * @param command 命令类型
     * @param tableName 表名
     * @param columns 列名列表
     * @param values 值列表
     * @return 协议字符串
     */
    static QString buildRequest(ProtocolCommand command,
                               const QString& tableName,
                               const QStringList& columns,
                               const QStringList& values);

    /**
     * @brief 解析响应协议
     * @param data 原始数据
     * @param success [输出] 是否成功
     * @param codeOrMessage [输出] 错误码或成功消息
     * @param errorMessage [输出] 错误消息（仅当success=false时有效）
     * @return 是否解析成功
     */
    static bool parseResponse(const QString& data,
                             bool& success,
                             QString& codeOrMessage,
                             QString& errorMessage);

    /**
     * @brief 构建成功响应
     * @param message 成功消息
     * @return 协议字符串
     */
    static QString buildOkResponse(const QString& message);

    /**
     * @brief 构建错误响应
     * @param errorCode 错误码
     * @param errorMessage 错误消息
     * @return 协议字符串
     */
    static QString buildErrorResponse(int errorCode, const QString& errorMessage);

    /**
     * @brief 命令枚举转字符串
     * @param cmd 命令枚举
     * @return 命令字符串
     */
    static QString commandToString(ProtocolCommand cmd);

    /**
     * @brief 字符串转命令枚举
     * @param str 命令字符串
     * @return 命令枚举
     */
    static ProtocolCommand stringToCommand(const QString& str);

private:
    /**
     * @brief 分割协议字段（处理转义）
     * @param data 原始数据
     * @param delimiter 分隔符
     * @return 分割后的字段列表
     */
    static QStringList splitFields(const QString& data, char delimiter);
};

#endif // PROTOCOL_H
