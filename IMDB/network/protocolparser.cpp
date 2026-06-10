/**
 * @file protocolparser.cpp
 * @brief 管道协议解析器实现
 * @author SimpleIMDB Team
 * @date 2024
 */

#include "protocolparser.h"

/**
 * @brief 检测是否为管道协议格式
 */
bool ProtocolParser::isProtocol(const QString& line)
{
    // 判断标准：首字段是已知命令名（含|时取第一个字段，无|时取整行）
    // 例如 SHOW_TABLES、PING、INSERT|table|... 都能识别
    QString upper = line.trimmed().toUpper();
    if (upper.isEmpty()) return false;

    QString firstField = upper.section('|', 0, 0).trimmed();
    return (commandFromName(firstField) != PCMD_UNKNOWN);
}

/**
 * @brief 命令名 → 命令类型
 */
ProtoCommand ProtocolParser::commandFromName(const QString& name)
{
    QString upper = name.trimmed().toUpper();

    if (upper == "CREATE")               return PCMD_CREATE;
    if (upper == "SET_PK")               return PCMD_SET_PK;
    if (upper == "CREATE_INDEX")         return PCMD_CREATE_INDEX;
    if (upper == "INSERT")               return PCMD_INSERT;
    if (upper == "UPDATE_OR_INSERT")     return PCMD_UPDATE_OR_INSERT;
    if (upper == "DELETE")              return PCMD_DELETE;
    if (upper == "DELETE_RANGE")         return PCMD_DELETE_RANGE;
    if (upper == "SELECT")              return PCMD_SELECT;
    if (upper == "SELECT_RANGE")         return PCMD_SELECT_RANGE;
    if (upper == "SELECT_ALL")          return PCMD_SELECT_ALL;
    if (upper == "DROP")                return PCMD_DROP;
    if (upper == "SHOW_TABLES")         return PCMD_SHOW_TABLES;
    if (upper == "LOAD_FROM_DB")        return PCMD_LOAD_FROM_DB;
    if (upper == "SELECT_IN")           return PCMD_SELECT_IN;
    if (upper == "DELETE_IN")           return PCMD_DELETE_IN;
    if (upper == "DESC")                return PCMD_DESC;
    if (upper == "UPDATE")              return PCMD_UPDATE;

    return PCMD_UNKNOWN;
}

/**
 * @brief 命令类型 → 命令名
 */
QString ProtocolParser::commandName(ProtoCommand cmd)
{
    switch (cmd)
    {
    case PCMD_CREATE:            return QString("CREATE");
    case PCMD_SET_PK:            return QString("SET_PK");
    case PCMD_CREATE_INDEX:      return QString("CREATE_INDEX");
    case PCMD_INSERT:            return QString("INSERT");
    case PCMD_UPDATE_OR_INSERT:   return QString("UPDATE_OR_INSERT");
    case PCMD_DELETE:            return QString("DELETE");
    case PCMD_DELETE_RANGE:      return QString("DELETE_RANGE");
    case PCMD_SELECT:            return QString("SELECT");
    case PCMD_SELECT_RANGE:      return QString("SELECT_RANGE");
    case PCMD_SELECT_ALL:        return QString("SELECT_ALL");
    case PCMD_DROP:              return QString("DROP");
    case PCMD_SHOW_TABLES:       return QString("SHOW_TABLES");
    case PCMD_LOAD_FROM_DB:      return QString("LOAD_FROM_DB");
    case PCMD_SELECT_IN:         return QString("SELECT_IN");
    case PCMD_DELETE_IN:         return QString("DELETE_IN");
    case PCMD_DESC:              return QString("DESC");
    case PCMD_UPDATE:            return QString("UPDATE");
    default:                    return QString("UNKNOWN");
    }
}

/**
 * @brief 解析 key=value 字段
 */
bool ProtocolParser::parseField(const QString& part, QString& key, QString& value)
{
    int eqPos = part.indexOf('=');
    if (eqPos == -1)
    {
        return false;
    }

    key = part.left(eqPos).trimmed();
    value = part.mid(eqPos + 1);
    // 值不去 trim――保留首尾空格（如果有意传入）
    return (!key.isEmpty());
}

/**
 * @brief 解析协议命令
 */
ProtoRequest ProtocolParser::parse(const QString& line)
{
    ProtoRequest req;
    QString trimmed = line.trimmed();
    if (trimmed.isEmpty())
    {
        req.hasError = true;
        req.errorMsg = "空命令";
        return req;
    }

    // 按 | 分割
    QStringList parts = trimmed.split('|');

    // 第一部分：命令名
    if (parts.isEmpty())
    {
        req.hasError = true;
        req.errorMsg = "无效格式";
        return req;
    }

    req.command = commandFromName(parts.at(0));
    if (req.command == PCMD_UNKNOWN)
    {
        req.hasError = true;
        req.errorMsg = QString("未知命令: %1").arg(parts.at(0));
        return req;
    }

    // 根据命令类型解析后续字段
    switch (req.command)
    {
    case PCMD_SHOW_TABLES:
        // SHOW_TABLES 无参数
        break;

    case PCMD_LOAD_FROM_DB:
        // LOAD_FROM_DB|table
        if (parts.size() < 2)
        {
            req.hasError = true;
            req.errorMsg = "LOAD_FROM_DB: 需要表名";
            break;
        }
        req.tableName = parts.at(1).trimmed();
        if (req.tableName.isEmpty())
        {
            req.hasError = true;
            req.errorMsg = "LOAD_FROM_DB: 表名为空";
        }
        break;

    case PCMD_CREATE:
        // CREATE|table|col1|col2|...
        if (parts.size() < 3)
        {
            req.hasError = true;
            req.errorMsg = "CREATE: 需要表名和至少一个列";
            break;
        }
        req.tableName = parts.at(1).trimmed();
        for (int i = 2; i < parts.size(); ++i)
        {
            QString raw = parts.at(i).trimmed();
            if (raw.isEmpty()) continue;

            // 支持 col_name:TYPE 格式，不指定类型默认 STRING
            int colonPos = raw.indexOf(':');
            if (colonPos != -1)
            {
                req.createColumns.append(raw.left(colonPos).trimmed());
                req.createTypes.append(raw.mid(colonPos + 1).trimmed().toUpper());
            }
            else
            {
                req.createColumns.append(raw);
                req.createTypes.append(QString("STRING:256"));
            }
        }
        if (req.tableName.isEmpty() || req.createColumns.isEmpty())
        {
            req.hasError = true;
            req.errorMsg = "CREATE: 表名或列为空";
        }
        break;

    case PCMD_SET_PK:
        // SET_PK|table|pk_col
        if (parts.size() < 3)
        {
            req.hasError = true;
            req.errorMsg = "SET_PK: 需要表名和主键列名";
            break;
        }
        req.tableName = parts.at(1).trimmed();
        req.pkColumn  = parts.at(2).trimmed();
        if (req.tableName.isEmpty() || req.pkColumn.isEmpty())
        {
            req.hasError = true;
            req.errorMsg = "SET_PK: 表名或主键列为空";
        }
        break;

    case PCMD_CREATE_INDEX:
        // CREATE_INDEX|table|col
        if (parts.size() < 3)
        {
            req.hasError = true;
            req.errorMsg = "CREATE_INDEX: 需要表名和列名";
            break;
        }
        req.tableName   = parts.at(1).trimmed();
        req.indexColumn = parts.at(2).trimmed();
        if (req.tableName.isEmpty() || req.indexColumn.isEmpty())
        {
            req.hasError = true;
            req.errorMsg = "CREATE_INDEX: 表名或列为空";
        }
        break;

    case PCMD_INSERT:
    case PCMD_UPDATE_OR_INSERT:
        // INSERT|table|col1=val1|col2=val2|...
        if (parts.size() < 3)
        {
            req.hasError = true;
            req.errorMsg = QString("%1: 需要表名和至少一个字段")
                          .arg(commandName(req.command));
            break;
        }
        req.tableName = parts.at(1).trimmed();
        for (int i = 2; i < parts.size(); ++i)
        {
            QString key, value;
            if (parseField(parts.at(i), key, value))
            {
                req.fields.insert(key, QVariant(value));
            }
        }
        if (req.tableName.isEmpty() || req.fields.isEmpty())
        {
            req.hasError = true;
            req.errorMsg = QString("%1: 表名或字段为空")
                          .arg(commandName(req.command));
        }
        break;

    case PCMD_DELETE:
    case PCMD_SELECT:
        // DELETE|table|col1=val1|col2=val2
        // SELECT|table|col1=val1|col2=val2
        if (parts.size() < 3)
        {
            req.hasError = true;
            req.errorMsg = QString("%1: 需要表名和至少一个条件")
                          .arg(commandName(req.command));
            break;
        }
        req.tableName = parts.at(1).trimmed();
        for (int i = 2; i < parts.size(); ++i)
        {
            QString key, value;
            if (parseField(parts.at(i), key, value))
            {
                req.fields.insert(key, QVariant(value));
            }
        }
        if (req.tableName.isEmpty() || req.fields.isEmpty())
        {
            req.hasError = true;
            req.errorMsg = QString("%1: 表名或条件为空")
                          .arg(commandName(req.command));
        }
        break;

    case PCMD_DELETE_RANGE:
    case PCMD_SELECT_RANGE:
        // DELETE_RANGE|table|col|from_val|to_val
        // SELECT_RANGE|table|col|from_val|to_val
        if (parts.size() < 5)
        {
            req.hasError = true;
            req.errorMsg = QString("%1: 需要 table|col|from|to")
                          .arg(commandName(req.command));
            break;
        }
        req.tableName  = parts.at(1).trimmed();
        req.rangeColumn = parts.at(2).trimmed();
        req.rangeFrom   = parts.at(3);
        req.rangeTo     = parts.at(4);
        if (req.tableName.isEmpty() || req.rangeColumn.isEmpty())
        {
            req.hasError = true;
            req.errorMsg = QString("%1: 参数不完整")
                          .arg(commandName(req.command));
        }
        break;

    case PCMD_DESC:
        // DESC|table
        if (parts.size() < 2)
        {
            req.hasError = true;
            req.errorMsg = "DESC: 需要表名";
            break;
        }
        req.tableName = parts.at(1).trimmed();
        if (req.tableName.isEmpty())
        {
            req.hasError = true;
            req.errorMsg = "DESC: 表名为空";
        }
        break;

    case PCMD_SELECT_IN:
    case PCMD_DELETE_IN:
        // SELECT_IN|table|col|val1|val2|...
        if (parts.size() < 4)
        {
            req.hasError = true;
            req.errorMsg = QString("%1: 需要 table|col|至少一个值")
                          .arg(commandName(req.command));
            break;
        }
        req.tableName  = parts.at(1).trimmed();
        req.rangeColumn = parts.at(2).trimmed();  // 复用 rangeColumn 存 IN 列名
        for (int i = 3; i < parts.size(); ++i)
        {
            QString v = parts.at(i);
            if (!v.isEmpty())
            {
                req.inValues.append(v);
            }
        }
        if (req.tableName.isEmpty() || req.rangeColumn.isEmpty() || req.inValues.isEmpty())
        {
            req.hasError = true;
            req.errorMsg = QString("%1: 参数不完整").arg(commandName(req.command));
        }
        break;

    case PCMD_SELECT_ALL:
        // SELECT_ALL|table
        if (parts.size() < 2)
        {
            req.hasError = true;
            req.errorMsg = "SELECT_ALL: 需要表名";
            break;
        }
        req.tableName = parts.at(1).trimmed();
        if (req.tableName.isEmpty())
        {
            req.hasError = true;
            req.errorMsg = "SELECT_ALL: 表名为空";
        }
        break;

    case PCMD_DROP:
        // DROP|table
        if (parts.size() < 2)
        {
            req.hasError = true;
            req.errorMsg = "DROP: 需要表名";
            break;
        }
        req.tableName = parts.at(1).trimmed();
        if (req.tableName.isEmpty())
        {
            req.hasError = true;
            req.errorMsg = "DROP: 表名为空";
        }
        break;

    case PCMD_UPDATE:
    {
        // UPDATE|table|SET|field1=val1|field2=val2|WHERE|cond1=val1|cond2=val2
        // 或 UPDATE|table|SET|field1=val1 （全表更新）
        if (parts.size() < 4)
        {
            req.hasError = true;
            req.errorMsg = "UPDATE: 格式错误，需要 UPDATE|table|SET|field=val";
            break;
        }
        req.tableName = parts.at(1).trimmed();

        // 扫描 SET 和 WHERE 关键字
        bool inSet = false;
        bool inWhere = false;
        for (int i = 2; i < parts.size(); ++i)
        {
            QString part = parts.at(i).trimmed();
            if (part.toUpper() == "SET")
            {
                inSet = true;
                inWhere = false;
                continue;
            }
            else if (part.toUpper() == "WHERE")
            {
                inSet = false;
                inWhere = true;
                continue;
            }

            // 解析 key=value
            QString key, value;
            if (parseField(parts.at(i), key, value))
            {
                if (inSet)
                {
                    req.setFields.insert(key, QVariant(value));
                }
                else if (inWhere)
                {
                    req.fields.insert(key, QVariant(value));
                }
                // 如果没有 SET/WHERE 关键字，默认当作 SET 字段
                else
                {
                    req.setFields.insert(key, QVariant(value));
                }
            }
        }

        if (req.tableName.isEmpty() || req.setFields.isEmpty())
        {
            req.hasError = true;
            req.errorMsg = "UPDATE: 表名或SET字段为空";
        }
        break;
    }

    default:
        req.hasError = true;
        req.errorMsg = "未实现的命令";
        break;
    }

    return req;
}
