/**
 * @file writeoperation.cpp
 * @brief 写操作结构体实现
 * @author Alex (Engineer)
 * @date 2024
 */

#include "writeoperation.h"
#include "common/utils.h"
#include <QDataStream>

/**
 * @brief 默认构造函数
 */
WriteOperation::WriteOperation()
    : timestamp(QDateTime::currentDateTime())
    , type(WRITE_UNKNOWN)
{
}

/**
 * @brief 析构函数
 */
WriteOperation::~WriteOperation()
{
}

/**
 * @brief 拷贝构造函数
 */
WriteOperation::WriteOperation(const WriteOperation& other)
{
    timestamp = other.timestamp;
    type = other.type;
    tableName = other.tableName;
    data = other.data;
    recordId = other.recordId;
}

/**
 * @brief 赋值操作符
 */
WriteOperation& WriteOperation::operator=(const WriteOperation& other)
{
    if (this != &other)
    {
        timestamp = other.timestamp;
        type = other.type;
        tableName = other.tableName;
        data = other.data;
        recordId = other.recordId;
    }
    return *this;
}

/**
 * @brief 转换为可读字符串
 */
QString WriteOperation::toString() const
{
    QString typeStr;
    switch (type)
    {
    case WRITE_INSERT:
        typeStr = "INSERT";
        break;
    case WRITE_UPDATE:
        typeStr = "UPDATE";
        break;
    case WRITE_DELETE:
        typeStr = "DELETE";
        break;
    default:
        typeStr = "UNKNOWN";
        break;
    }
    
    return QString("[%1] %2 %3 (recordId=%4)")
           .arg(timestamp.toString("yyyy-MM-dd hh:mm:ss"))
           .arg(typeStr)
           .arg(tableName)
           .arg(recordId);
}

/**
 * @brief 序列化为字节数组
 */
QByteArray WriteOperation::toByteArray() const
{
    QByteArray buffer;
    QDataStream stream(&buffer, QIODevice::WriteOnly);
    stream.setVersion(QDataStream::Qt_4_7);
    
    // 写入时间戳
    stream << timestamp;
    
    // 写入操作类型
    stream << static_cast<qint32>(type);
    
    // 写入表名
    stream << tableName;
    
    // 写入数据
    stream << data;
    
    // 写入记录ID
    stream << recordId;
    
    return buffer;
}

/**
 * @brief 从字节数组反序列化
 */
bool WriteOperation::fromByteArray(const QByteArray& data)
{
    QDataStream stream(data);
    stream.setVersion(QDataStream::Qt_4_7);
    
    // 读取时间戳
    stream >> timestamp;
    
    // 读取操作类型
    qint32 typeValue = 0;
    stream >> typeValue;
    type = static_cast<WriteOperationType>(typeValue);
    
    // 读取表名
    stream >> tableName;
    
    // 读取数据
    stream >> this->data;
    
    // 读取记录ID
    stream >> recordId;
    
    return (stream.status() == QDataStream::Ok);
}
