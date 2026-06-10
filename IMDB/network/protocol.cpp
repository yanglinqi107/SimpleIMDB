/**
 * @file protocol.cpp
 * @brief 协议解析实现
 * @author Alex (Engineer)
 * @date 2024
 */

#include "protocol.h"
#include "common/utils.h"

/**
 * @brief 构造函数
 * @param parent 父对象
 */
Protocol::Protocol(QObject* parent)
    : QObject(parent)
{
}

/**
 * @brief 析构函数
 */
Protocol::~Protocol()
{
}

/**
 * @brief 解析请求协议
 */
bool Protocol::parseRequest(const QString& data,
                           ProtocolCommand& command,
                           QString& tableName,
                           QStringList& columns,
                           QStringList& values,
                           QString& errorMsg)
{
    // 清空输出参数
    command = CMD_UNKNOWN;
    tableName.clear();
    columns.clear();
    values.clear();
    errorMsg.clear();
    
    // 检查数据是否为空
    if (data.isEmpty())
    {
        errorMsg = "Empty request data";
        return false;
    }
    
    // 按 '|' 分割字段
    QStringList fields = splitFields(data, '|');
    
    if (fields.size() < 2)
    {
        errorMsg = "Invalid request format: at least 2 fields required";
        return false;
    }
    
    // 解析命令
    command = stringToCommand(fields.at(0));
    if (command == CMD_UNKNOWN)
    {
        errorMsg = QString("Unknown command: %1").arg(fields.at(0));
        return false;
    }
    
    // 解析表名
    tableName = fields.at(1).trimmed();
    if (tableName.isEmpty())
    {
        errorMsg = "Table name is empty";
        return false;
    }
    
    // 解析列名（如果有）
    if (fields.size() >= 3 && !fields.at(2).trimmed().isEmpty())
    {
        columns = Utils::splitString(fields.at(2), ',');
    }
    
    // 解析值（如果有）
    if (fields.size() >= 4 && !fields.at(3).trimmed().isEmpty())
    {
        values = Utils::splitString(fields.at(3), ',');
    }
    
    return true;
}

/**
 * @brief 构建请求协议
 */
QString Protocol::buildRequest(ProtocolCommand command,
                              const QString& tableName,
                              const QStringList& columns,
                              const QStringList& values)
{
    QStringList fields;
    
    // 命令
    fields.append(commandToString(command));
    
    // 表名
    fields.append(tableName);
    
    // 列名
    if (!columns.isEmpty())
    {
        fields.append(Utils::joinString(columns, ","));
    }
    else
    {
        fields.append("");
    }
    
    // 值
    if (!values.isEmpty())
    {
        fields.append(Utils::joinString(values, ","));
    }
    else
    {
        fields.append("");
    }
    
    return Utils::joinString(fields, "|");
}

/**
 * @brief 解析响应协议
 */
bool Protocol::parseResponse(const QString& data,
                            bool& success,
                            QString& codeOrMessage,
                            QString& errorMessage)
{
    success = false;
    codeOrMessage.clear();
    errorMessage.clear();
    
    if (data.isEmpty())
    {
        errorMessage = "Empty response data";
        return false;
    }
    
    QStringList fields = splitFields(data, '|');
    
    if (fields.size() < 1)
    {
        errorMessage = "Invalid response format";
        return false;
    }
    
    QString status = fields.at(0).trimmed().toUpper();
    
    if (status == "OK")
    {
        success = true;
        if (fields.size() >= 2)
        {
            codeOrMessage = fields.at(1);
        }
    }
    else if (status == "ERROR")
    {
        success = false;
        if (fields.size() >= 2)
        {
            codeOrMessage = fields.at(1);  // 错误码
        }
        if (fields.size() >= 3)
        {
            errorMessage = fields.at(2);  // 错误消息
        }
    }
    else
    {
        errorMessage = QString("Unknown response status: %1").arg(status);
        return false;
    }
    
    return true;
}

/**
 * @brief 构建成功响应
 */
QString Protocol::buildOkResponse(const QString& message)
{
    return QString("OK|%1").arg(message);
}

/**
 * @brief 构建错误响应
 */
QString Protocol::buildErrorResponse(int errorCode, const QString& errorMessage)
{
    return QString("ERROR|%1|%2").arg(errorCode).arg(errorMessage);
}

/**
 * @brief 命令枚举转字符串
 */
QString Protocol::commandToString(ProtocolCommand cmd)
{
    switch (cmd)
    {
    case CMD_INSERT:
        return "INSERT";
    case CMD_SELECT:
        return "SELECT";
    case CMD_UPDATE:
        return "UPDATE";
    case CMD_DELETE:
        return "DELETE";
    case CMD_CREATE:
        return "CREATE";
    case CMD_DROP:
        return "DROP";
    case CMD_SHOW:
        return "SHOW";
    case CMD_PING:
        return "PING";
    case CMD_QUIT:
        return "QUIT";
    case CMD_UNKNOWN:
    default:
        return "UNKNOWN";
    }
}

/**
 * @brief 字符串转命令枚举
 */
ProtocolCommand Protocol::stringToCommand(const QString& str)
{
    QString upper = str.trimmed().toUpper();
    
    if (upper == "INSERT")
    {
        return CMD_INSERT;
    }
    else if (upper == "SELECT")
    {
        return CMD_SELECT;
    }
    else if (upper == "UPDATE")
    {
        return CMD_UPDATE;
    }
    else if (upper == "DELETE")
    {
        return CMD_DELETE;
    }
    else if (upper == "CREATE")
    {
        return CMD_CREATE;
    }
    else if (upper == "DROP")
    {
        return CMD_DROP;
    }
    else if (upper == "SHOW")
    {
        return CMD_SHOW;
    }
    else if (upper == "PING")
    {
        return CMD_PING;
    }
    else if (upper == "QUIT")
    {
        return CMD_QUIT;
    }
    else
    {
        return CMD_UNKNOWN;
    }
}

/**
 * @brief 分割协议字段（处理转义）
 * @param data 原始数据
 * @param delimiter 分隔符
 * @return 分割后的字段列表
 * 
 * 注意：当前实现为简单分割，未处理转义。
 * 如果未来需要支持字段中包含 '|' 字符，需要实现转义逻辑。
 */
QStringList Protocol::splitFields(const QString& data, char delimiter)
{
    return Utils::splitString(data, delimiter);
}
